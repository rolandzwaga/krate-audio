# Gradus audit — 2027-01-01

Plugin version 1.12.2. Fix plan: [fix-plan.md](fix-plan.md).

## 1. Summary

Gradus does not yet deliver a reliable note stream: Slide steps leave notes hanging, and echoes, chords, ratchets, swing, ranges and several note modes play other notes or levels than set. One finding is critical and eleven are high, all confirmed, and a number of factory presets do not play what they were built to play.

**Stuck and stray notes.** Every Slide step to another pitch leaves a note on for good (GRA-001). Notes also hang in Sequencer mode after re-activation (GRA-019, F4 / GMF-001 incomplete), a pending release is lost by deactivation (GRA-028, F4 / GMF-001), and refused note-offs are lost (GRA-F202). Old ratchet hits play when the next key is pressed (GRA-022). A loop wrap inside a block doubles the downbeat (GRA-013).

**Echoes.** An echo on a sounding pitch restrikes it and cuts the next note (GRA-002). Echoes get dropped (GRA-003), hold for minutes (GRA-004) or drift after tempo changes (GRA-023).

**Wrong pitches and levels.** Ratcheted chords fall to velocity 1 (GRA-006). Range Skip does not skip (GRA-007), and Wrap gives wrong pitch classes (GRA-011). Quantize In drops one key eleven semitones in ten scales (GRA-010). Gravity repeats one note (GRA-014). Markov presets lose their character (GRA-009, GRA-046), and an Octave Range above 1 makes Walk and Markov jump octaves (GRA-033). One key on two channels ends at the first release (GRA-F301).

**Timing.** Lane Swing at 1x skips steps (GRA-008). Speed curves slow the lane (GRA-031), and moving Swing displaces the pattern (GRA-056). Ratchet humanize is uneven (GRA-039, GMF-009 sibling). Retrigger Beat misses or misplaces bar lines (GRA-048, GRA-054). Gate above 100 % does nothing on chords (GRA-040, PLAUSIBLE).

**Factory presets.** Echoes shrink to clicks (GRA-015), speed curves are flat (GRA-017), Markov matrices are missing (GRA-018), pitch lanes use the wrong unit (GRA-F101), and others have wrong scales, ties or dead lanes (GRA-038, GRA-045, GRA-050).

**On screen and in the audition.** Playheads show the next step (GRA-053), the Euclidean ring shows another rhythm (GRA-012), Delay lane and piano-roll editing misbehave (GRA-025, GRA-026, GRA-027), two Speed Curve Depth problems remain (GRA-043, GRA-044, F14 incomplete), and the audition clicks (GRA-042). The AUv3 build sends no MIDI (GRA-F201).

**Not looked at.** No finding was reproduced in a running editor, no AU build or real host was run, and several ring, lane-editor and step-menu files were not read or only partly read. Speed-curve table baking, Spice and Dice at run time, and thread safety under a sanitizer were not tested. The low findings with status UNVERIFIED have not been checked, including GRA-058 to GRA-061, GRA-063 to GRA-073, GRA-075 to GRA-081, GRA-F102 to GRA-F105 and GRA-F304.

## 2. Statistics

| Severity | CONFIRMED | PLAUSIBLE | UNVERIFIED | Total |
|---|---|---|---|---|
| critical | 1 | 0 | 0 | 1 |
| high | 11 | 0 | 0 | 11 |
| medium | 43 | 1 | 0 | 44 |
| low | 7 | 0 | 27 | 34 |

Refuted: 2. CONFIRMED = the verifier agreed; PLAUSIBLE = the verifiers disagreed or could not settle it; UNVERIFIED = nobody checked it (the low findings, by design, and anything the agent ceiling cut off).

## 3. Scope

This audit covers what the two audits of July 2026 (`specs/_analysis_/gradus-audit-plan.md`, `specs/gradus-midi-flow-audit-plan.md`) did not: code rewritten since commit 73fd6c48, the musical behaviour of every mode and lane, the published literature, new measurements, and whether the July fixes still hold. Defects of the shared arpeggiator engine that the Ruinae audit (`specs/ruinae-audit-2/`) reported are not repeated. Left out because a permanent check guards it: allocation in `process()`, the state and preset paths, block size and sample rate (the rows in `plugins/gradus/tests/block_rate_baseline.txt` are known), editor windows and zoom, compiler warnings, fast-math and portability. Left out by choice: documentation drift, duplicated code and general code quality.

```text

echoes
  read: dsp/include/krate/dsp/processors/midi_note_delay.h, plugins/gradus/src/processor/processor.cpp (setActive, setupProcessing, getTailSamples, transport edge, render, delayStepConfig, delay and source parts of applyParamsToEngine), dsp/include/krate/dsp/core/note_value.h (dropdown table, noteToDelayMs, dropdownToDelayMs), dsp/include/krate/dsp/processors/arpeggiator_core.cpp (only where delayStep is stamped and the lane advances), dsp/include/krate/dsp/systems/voice_allocator.h (noteOn, noteOff, retriggerNote), plugins/gradus/src/dsp/audition_voice.h, plugins/gradus/src/parameters/arpeggiator_params.h (MIDI Delay parts), tools/gradus_preset_generator.cpp (setMidiDelayStep and the five Arp v1.7 presets), dsp/tests/unit/processors/midi_note_delay_test.cpp (parts)
  not checked: The diffs against 73fd6c48 were not read line by line; the functions were read as they are now.; transport_sync.h was not read: MidiNoteDelay does not include it.; State load and a delay step switched off while echoes wait were not run. From the code, echoes already scheduled play on with their old settings, as they do after a Sequencer transport stop or a source change (measured: 8 repeats at 1/2 run 7.9 s on).; Delay step with ratchets, strum and late humanized notes was checked in the code only (each NoteOn carries its own delayStep), not by a run.; Echo times at tempos below 20 or above 300 BPM, where noteToDelayMs clamps the tempo, were not compared with the arp clock.
editor-wiring
  read: plugins/gradus/src/controller/controller.cpp, plugins/gradus/src/controller/controller_arp.cpp, plugins/gradus/src/controller/controller_view_sync.cpp, plugins/gradus/src/controller/controller_verify_view.cpp, plugins/gradus/src/controller/editor_views.h, plugins/gradus/src/controller/source_mode_disable_list.h, plugins/gradus/src/ui/detail_strip.h, plugins/gradus/src/ui/ring_renderer.h, plugins/gradus/src/ui/ring_geometry.h (hit test and radius parts), plugins/gradus/src/ui/ring_data_bridge.h, plugins/gradus/src/ui/ring_display.h, plugins/gradus/src/ui/midi_delay_lane_editor.h, plugins/gradus/src/ui/piano_roll_view.h, plugins/gradus/src/ui/piano_roll_view_logic.h (state machine, playhead), plugins/gradus/src/ui/speed_curve_editor.h, plugins/gradus/src/ui/speed_curve_data.h, plugins/gradus/src/ui/markov_matrix_editor.h (interaction and drawing), plugins/gradus/src/ui/pin_flag_strip.h, plugins/shared/src/ui/arp_lane_header.h (menus, clicks), plugins/shared/src/ui/arp_step_menu.h, plugins/shared/src/ui/arp_lane_editor.h (transforms), plugins/gradus/resources/editor.uidesc (control tags checked against plugin_ids.h, layout of contextual controls and piano roll)
  not checked: Step-menu and click editing code of arp_condition_lane.h, arp_chord_lane.h, arp_inversion_lane.h and arp_modifier_lane.h beyond the excerpts read; plugins/shared/src/ui/arp_lane_container.h, arp_lane.h, arp_lane_view_creator.h; lane_tab_bar.h, euclidean_center.h, speed_curve_presets.h, pin_flag_strip_logic.h; Any finding was not reproduced in a running editor
followup-1
  read: tools/gradus_preset_generator.cpp, dsp/include/krate/dsp/processors/arpeggiator_core.cpp, dsp/include/krate/dsp/core/scale_harmonizer.h, dsp/include/krate/dsp/core/euclidean_pattern.h, plugins/gradus/tests/unit/vst/factory_preset_load_test.cpp, specs/gradus-audit/probes/audit_audibility-presets.csv
  not checked: The number of notes that clamp at 0 or 127 per preset: the probe file holds only the lowest and highest pitch.; The lanes other than pitch of the Performance, Chords, Advanced and v1.5 to v1.7 presets were not compared with their comments.; No preset was rendered again: played intervals are computed from the scale table, ranges come from the existing probe file.; tools/ruinae_preset_generator.cpp has arp presets with the same kind of pitch lanes; whether they mix semitones and degrees was not checked.; Lane lengths against the numbers in the Polymetric names were checked and all match.
followup-2
  read: extern/vst3sdk/public.sdk/source/vst/auv3wrapper/Shared/AUv3Wrapper.mm (search over the whole file; render block and bus setup read), extern/vst3sdk/public.sdk/source/vst/auv3wrapper/CMakeLists.txt, extern/vst3sdk/public.sdk/source/vst/auwrapper/auwrapper.mm (Render, processOutputEvents, MIDIOutputCallbackHelper, MIDI output properties: events with equal offsets keep their order, and the split at the full 1024-byte packet list sends the rest in order without loss; no defect found), extern/vst3sdk/public.sdk/source/vst/hosting/eventlist.cpp, extern/vst3sdk/public.sdk/source/vst/basewrapper/basewrapper.cpp (setupBuses), extern/vst3sdk/public.sdk/source/vst/utility/midiconvert.h (midi7BitFromNormalized), plugins/gradus/src/processor/processor.cpp (render), dsp/include/krate/dsp/processors/midi_note_delay.h (process, passInput), plugins/gradus/tests/unit/processor/event_cap_overflow_test.cpp, plugins/gradus/MANUAL.md (audition, MIDI Output, System Requirements), plugins/gradus/docs/index.html (search), plugins/gradus/CHANGELOG.md (1.7.1), cmake/KrateVstguiPatch.cmake
  not checked: Neither wrapper was built or run: that needs macOS. Both AU statements come from the source; the event loss was measured on Linux with the SDK's EventList at the wrapper's size.; The output event list limits of closed-source VST3 hosts are unknown. JUCE 8.0.4's VST3 host list (juce_VST3Common.h, addEvent) has no limit.; Whether every AUv2 host accepts two MIDI output callbacks in one render call, which the split packet list causes.; Which AUv3 hosts would show and route a MIDI output of an 'aumu' unit once the wrapper sends it.
followup-3
  read: plugins/gradus/src/controller/controller.h (class declaration), plugins/gradus/src/processor/processor.cpp (setActive, onEvent, onNoteOn, onNoteOff, onParam, play edge, latch and source mode in applyParamsToEngine), plugins/gradus/src/plugin_ids.h (3741-4003), plugins/shared/src/midi/midi_event_dispatcher.h (dispatchMidiEvent), dsp/include/krate/dsp/processors/arpeggiator_core.h (reset, noteOn, noteOff, setters, requestPanicNoteOff), dsp/include/krate/dsp/primitives/held_note_buffer.h (HeldNoteBuffer), dsp/include/krate/dsp/processors/midi_note_delay.h (reset, flushWithNoteOffs), plugins/ruinae/src/controller/controller.cpp (getMidiControllerAssignment), plugins/gradus/MANUAL.md (searched for latch, pedal, panic, bend, channel)
  not checked: What real hosts send on stop or panic (NoteOffs, CC 123 or both): no host was run; One key on two channels in Sequencer mode: the probe's Sequencer run emitted no notes (rest flags at their default), so that part is read from the code only; How the CCs would arrive in the AUv2 / AUv3 builds beyond their use of getMidiControllerAssignment; The numbers come from a scratch program linked against the existing build/linux-release archives, not from a gradus_tests case: tools/hooks/guard-test-scope.js refuses builds of the tree while only specs/ files are changed
july-fixes
  read: specs/_analysis_/gradus-audit-plan.md (findings table, F3, F11/F12), specs/gradus-midi-flow-audit-plan.md (findings table, GMF-001), plugins/gradus/CHANGELOG.md (1.10.4 to 1.12.2), plugins/gradus/src/processor/processor.cpp (lifecycle, process, render, setState, applyParamsToEngine excerpts), dsp/include/krate/dsp/processors/arpeggiator_core.h (lifecycle, input, sync, helpers), dsp/include/krate/dsp/processors/arpeggiator_core.cpp, dsp/include/krate/dsp/processors/midi_note_delay.h, excerpts of Gradus tests and controller ring code
  not checked: Hold (no report): F1, F2, F5, F6, F7, F8/F15, F9, F11, F12, F13, F14, F16, F17, F18, F19, GMF-002 to GMF-005, GMF-007, GMF-008, GMF-010 to GMF-013, GMF-015 to GMF-017, GMF-001 apart from the deferred-release case, F3 in Live mode, CHANGELOG re-struck gate / idle first step / rounding / Retrigger Beat / echo delay step / time order / tail. GMF-006 holds under the plugin's event headroom. F10 and GMF-014 are duplication/comment items (out of scope). Most were judged by code read or a named test's presence and assertions; no test was run.; Outside this area, for the note-lifecycle hunter: a Slide step overwrites currentArpNotes_ and emits no NoteOff for the previous note (arpeggiator_core.cpp 1224-1260); Gradus routes it straight to MIDI out, so check for a hanging note.; plugins/shared ring and lane-editor changes after July were not re-read beyond the ring callbacks.
lanes
  read: dsp/include/krate/dsp/processors/arpeggiator_core.cpp, dsp/include/krate/dsp/processors/arpeggiator_core.h, dsp/include/krate/dsp/primitives/arp_lane.h, dsp/include/krate/dsp/core/musical_step_clock.h, dsp/include/krate/dsp/core/euclidean_pattern.h, dsp/include/krate/dsp/core/chord_generator.h, dsp/include/krate/dsp/core/scale_harmonizer.h, plugins/gradus/src/processor/processor.cpp
  not checked: curve_table.h: the Bezier baking of the speed curve tables was not read; only the engine's use of a finished table was measured; arpeggiator_core.h was read in the parts that fireStep, fireSubStep and the lane state use, not the host sync and bar boundary code; Spice and Dice: read only (0 % is neutral in the code, the blend stays in range); no run with overlays; Conditions on a lane with another speed: left out, RUI-030 reports it; swing, curve or length jitter on the condition lane uses the same wrap test and should be covered by that fix
lit-generative
  read: dsp/include/krate/dsp/primitives/held_note_buffer.h, dsp/include/krate/dsp/processors/markov_matrices.h, dsp/include/krate/dsp/core/random.h, dsp/include/krate/dsp/processors/arpeggiator_core.h, dsp/include/krate/dsp/processors/arpeggiator_core.cpp, dsp/tests/unit/primitives/held_note_buffer_test.cpp, plugins/gradus/MANUAL.md
  not checked: Cell-by-cell comparison of the Jazz and Classical rows with published numbers: Lee gives frame-level chord matrices only as figures (dominated by the self-transition of a held chord) and Tymoczko and Newman give chord transitions as a graph without numbers; Liu prints no matrix, only recognition rates.; F. Pachet, P. Roy, G. Barbieri, Finite-length Markov processes with constraints, IJCAI 2011: host www.ijcai.org is blocked; only the account in arXiv:2006.09232 section 2.2 was read.; D. Levin, Y. Peres, Markov Chains and Mixing Times (reflecting and lazy walks, induced chains): host pages.uoregon.edu is blocked.; D. Temperley, A probabilistic model of melody perception, Cognitive Science 2008: host onlinelibrary.wiley.com is blocked.; Herremans, Chuan, Chew (arXiv:1812.04186) was only searched for its Markov passages; it gives no numbers to compare with.; Checked without a finding: Random with the modulo and the low bits (pair chi-square for 2 to 8 keys at lags 1 to 3 shows no audible bias, repeats 1/n); Walk with clamped ends (flat distribution, 1/n repeats at the ends; documented clamp); probability conditions (rates 0.100, 0.250, 0.500, 0.750, 0.900, independent between steps; conditions have a generator of their own); an all-zero matrix row (uniform fallback) and Dice values (documented).
lit-harmony
  read: dsp/include/krate/dsp/core/scale_harmonizer.h, dsp/include/krate/dsp/core/chord_generator.h, dsp/include/krate/dsp/processors/arpeggiator_core.cpp (chord, pitch, transpose, range and pin parts of fireStep, chord emission), dsp/include/krate/dsp/processors/arpeggiator_core.h (noteOn / noteOff quantise, scale setters, strum offsets), dsp/include/krate/dsp/primitives/held_note_buffer.h (octave shift and Chord mode), plugins/gradus/src/parameters/arpeggiator_params.h (scale, voicing and transpose registration and text), plugins/gradus/src/parameters/dropdown_mappings.h, plugins/gradus/src/controller/source_mode_disable_list.h, plugins/shared/src/ui/arp_lane_editor.h (pitch value text), tools/gradus_preset_generator.cpp (scale constants and the chord, range and pin presets), dsp/tests/unit/core/chord_generator_test.cpp, dsp/tests/unit/core/scale_harmonizer_test.cpp (quantise part)
  not checked: Published interval tables for Phrygian, Dorian and the other modes were compared by their names and step patterns (jazznet, Lipyanskiy sections 5.2 and 8.1, Amiot for whole tone); the sources print them as staff notation or relative modes, not as semitone tables. No deviation was found in the 16 tables or in the names on screen.; Chen and others, Chord jazzification (ISMIR 2020): used only through a text search; it describes chord colouring and voicing choices by a model, not rules for Drop-2 or Spread.; Himpel, geometry of music perception: used only through a text search; no rule on register limits that applies here.; Two held keys that Quantize In moves onto the same note were not followed through the held note buffer, because RUI-001 covers the release side.
lit-rhythm
  read: dsp/include/krate/dsp/core/euclidean_pattern.h, dsp/include/krate/dsp/processors/arpeggiator_core.cpp (processBlock event choice, fireSubStep, fireStep lane advance, Euclid, humanize, ratchet), dsp/include/krate/dsp/processors/arpeggiator_core.h (step clock, swing pair sync, ratchet durations, setters), plugins/gradus/src/ui/speed_curve_presets.h, plugins/gradus/src/ui/speed_curve_data.h, plugins/gradus/src/ui/euclidean_center.h, plugins/shared/src/parameters/arp_params_common.h (swing, humanize, Euclid text and ranges), plugins/gradus/src/parameters/arpeggiator_params.h (swing, ratchet shuffle, lane speeds), tools/gradus_preset_generator.cpp (presets with lane swing, jitter and Euclid)
  not checked: Friberg and Sundstroem 2002 itself (Music Perception, not among the given sources): used only second-hand; Wright and Berdahl 2006: only searched for its timing passages; its method is a trained model per instrument and metric position, with no number to compare with Humanize; Polymetre: the combined period was not measured with several lanes at once; from the code the lane speeds are multiples of 0.25 and exact in float, so without swing, jitter and speed curve each lane repeats as length and speed say and the common period is their least common multiple; Length jitter: read in the code (uniform whole steps, drawn at each wrap) but not measured; The drawn ring was not looked at in a running editor; its generator was compiled and compared
measured
  read: specs/gradus-audit/probes/audit_accuracy-results.txt, specs/gradus-audit/probes/audit_audibility-results.txt, specs/gradus-audit/probes/audit_accuracy.cpp.txt, dsp/include/krate/dsp/processors/arpeggiator_core.cpp, dsp/include/krate/dsp/processors/arpeggiator_core.h, dsp/include/krate/dsp/processors/midi_note_delay.h, dsp/include/krate/dsp/primitives/held_note_buffer.h, dsp/include/krate/dsp/core/chord_generator.h, plugins/shared/src/processor/host_transport.h, plugins/shared/src/processor/block_slicer.h, plugins/gradus/src/processor/processor.cpp, plugins/gradus/src/dsp/audition_voice.h, plugins/gradus/src/ui/speed_curve_data.h, tools/gradus_preset_generator.cpp
  not checked: Nothing was built or run here: every number is from the two probe result files. Of the accuracy probe only the host, the loop scenario and the definitions were read, not every judge function; the audibility probe's source was not read.; Left out because the Ruinae audit has them: Scale Quantize Input release (RUI-001: 7 presets still play 20 s after the last key, 94 of 100 random runs), ratchet with a gate above 100 % (RUI-029: 46 to 58 of 100 runs end with a note-on too many), Retrigger Beat with swing at 133.7 BPM (RUI-004).; Which hosts wrap a loop inside a process block was not verified; the probe simulates one.; The single random sets with a cause of their own (retriggerNote + gateLane + spiceDice; ratchet + chord + strum) were not replayed; they look like RUI-028 and RUI-029.; UpDown and DownUp with one key over 3 octaves play 60 72 84 60 72 84 instead of turning round: both readings are possible, no finding.; Inaudible timing errors (up to 1 sample of drift in 10 minutes, ratchet 4 up to 2.8 samples early, tempo ramp with swing 3 samples) are not reported.; Inert sections that are only an author's choice (jitter or speed on one-step lanes, gate lanes of the pads Spread Ninths and Latch Pad Builder, whose steps are all tied) are not reported.
modes
  read: dsp/include/krate/dsp/primitives/held_note_buffer.h, dsp/include/krate/dsp/processors/markov_matrices.h, dsp/include/krate/dsp/processors/arpeggiator_core.h, dsp/include/krate/dsp/processors/arpeggiator_core.cpp, dsp/include/krate/dsp/core/scale_harmonizer.h, plugins/gradus/src/processor/processor.cpp, plugins/gradus/CHANGELOG.md
  not checked: All measurements were made on NoteSelector and ArpeggiatorCore directly, not through the Gradus Processor; Sequences were run for 3 keys at octave range 3 in both octave modes, and for selected 1, 2, 4, 5, 8 and 9 key cases; 7 keys and range 1 of the directional modes only by reading the code; The same pitch held on two MIDI channels, and more than 32 keys: read, not measured, not reported; The statistical quality of Random and Walk beyond reading the generator calls
parameters
  read: plugins/gradus/src/plugin_ids.h, plugins/gradus/src/parameters/arpeggiator_params.h, plugins/gradus/src/parameters/component_state.h, plugins/shared/src/parameters/arp_params_common.h, plugins/gradus/src/processor/processor.cpp (setState, notify, policyOf, onParam, applyParamsToEngine), plugins/gradus/src/controller/controller.cpp (initialize, setComponentState, getParamStringByValue), tools/gradus_preset_format.h, tools/gradus_preset_generator.cpp (helpers and selected presets), all 60 factory .vstpreset files decoded
  not checked: Per-preset lane contents against names for the Classic, Acid, Euclidean, Polymetric and Generative categories beyond scale, mode, curve, delay, chord and Markov fields
process
  read: plugins/gradus/src/processor/processor.cpp, plugins/gradus/src/processor/processor.h, plugins/gradus/src/dsp/audition_voice.h, plugins/gradus/src/parameters/speed_curve_message.h, plugins/shared/src/processor/block_slicer.h, plugins/shared/src/processor/block_automation.h (lines 100-345), plugins/shared/src/processor/host_transport.h, plugins/shared/src/processor/process_bus.h, plugins/shared/src/midi/midi_event_dispatcher.h, dsp/include/krate/dsp/primitives/arp_lane.h, dsp/include/krate/dsp/processors/arpeggiator_core.h (setters, reset, panic, deferred events), dsp/include/krate/dsp/processors/arpeggiator_core.cpp (processBlockImpl, the source and lane part and the emission part of fireStep), dsp/include/krate/dsp/systems/voice_allocator.h (noteOn, noteOff, voiceFinished), plugins/shared/src/processor/block_event_cursor.h
  not checked: the rest of block_automation.h (curve interpolation, point pool overflow); no thread sanitizer run: the speed-curve hand-over and setState during process were followed by reading only; the findings were measured with a scratch program on the real Processor, not with the repository's test suite
sequencer
  read: dsp/include/krate/dsp/core/musical_step_clock.h, dsp/include/krate/dsp/core/transport_sync.h, dsp/include/krate/dsp/core/note_value.h, dsp/include/krate/dsp/processors/arpeggiator_core.cpp (processBlockImpl, fireStep), dsp/include/krate/dsp/processors/arpeggiator_core.h (lifecycle, note input, clock, sync, bar, panic, lane reset), dsp/include/krate/dsp/primitives/arp_lane.h, dsp/include/krate/dsp/primitives/held_note_buffer.h (HeldNoteBuffer), plugins/shared/src/processor/host_transport.h, plugins/gradus/src/processor/processor.cpp (setActive, setupProcessing, process, actOnHostCallFacts, render, applyParamsToEngine), specs/142-gradus-piano-roll-sequencer/spec.md (scenarios, FR, edge cases)
  not checked: Tempo ramps: left to RUI-008 and RUI-027, which cover them in the shared code; Swing together with Retrigger Beat: left to RUI-004; Tie and Slide before a retrigger: left to RUI-028; fireSubStep was only exercised through the probe, not read in full; Real host behaviour: all measurements drive Gradus::Processor with a synthetic ProcessContext. Checked and clean there: 1 hour of 1/16 at 130.7 BPM (31368 notes, worst error 0 samples), 1/64 triplets at 300 BPM in 8192-sample blocks, tempo sync switched off and on while playing, negative ppq at start, loop wrap inside a block

```

## 4. Measurements

- [audit_accuracy-A1-sync-133.7.csv](probes/audit_accuracy-A1-sync-133.7.csv)
- [audit_accuracy-A1-sync-240.csv](probes/audit_accuracy-A1-sync-240.csv)
- [audit_accuracy-A1-sync-60.csv](probes/audit_accuracy-A1-sync-60.csv)
- [audit_accuracy-A2-free.csv](probes/audit_accuracy-A2-free.csv)
- [audit_accuracy-A3-swing.csv](probes/audit_accuracy-A3-swing.csv)
- [audit_accuracy-A4-transport.csv](probes/audit_accuracy-A4-transport.csv)
- [audit_accuracy-A5-retrigger-beat.csv](probes/audit_accuracy-A5-retrigger-beat.csv)
- [audit_accuracy-B-live-echo.csv](probes/audit_accuracy-B-live-echo.csv)
- [audit_accuracy-B-live-latch-add.csv](probes/audit_accuracy-B-live-latch-add.csv)
- [audit_accuracy-B-live-latch-hold.csv](probes/audit_accuracy-B-live-latch-hold.csv)
- [audit_accuracy-B-live-mode-change.csv](probes/audit_accuracy-B-live-mode-change.csv)
- [audit_accuracy-B-live-preset-load.csv](probes/audit_accuracy-B-live-preset-load.csv)
- [audit_accuracy-B-live-to-sequencer.csv](probes/audit_accuracy-B-live-to-sequencer.csv)
- [audit_accuracy-B-live.csv](probes/audit_accuracy-B-live.csv)
- [audit_accuracy-B-sequencer-echo.csv](probes/audit_accuracy-B-sequencer-echo.csv)
- [audit_accuracy-B-sequencer-mode-change.csv](probes/audit_accuracy-B-sequencer-mode-change.csv)
- [audit_accuracy-B-sequencer-preset-load.csv](probes/audit_accuracy-B-sequencer-preset-load.csv)
- [audit_accuracy-B-sequencer-to-live.csv](probes/audit_accuracy-B-sequencer-to-live.csv)
- [audit_accuracy-B-sequencer.csv](probes/audit_accuracy-B-sequencer.csv)
- [audit_accuracy-B3-factory-presets.csv](probes/audit_accuracy-B3-factory-presets.csv)
- [audit_accuracy-B4-recipes.csv](probes/audit_accuracy-B4-recipes.csv)
- [audit_accuracy-C1-modes.csv](probes/audit_accuracy-C1-modes.csv)
- [audit_accuracy-C2-random-modes.csv](probes/audit_accuracy-C2-random-modes.csv)
- [audit_accuracy-D1-gate.csv](probes/audit_accuracy-D1-gate.csv)
- [audit_accuracy-D10-humanize.csv](probes/audit_accuracy-D10-humanize.csv)
- [audit_accuracy-D11-lane-rate-fast.csv](probes/audit_accuracy-D11-lane-rate-fast.csv)
- [audit_accuracy-D11-lane-rate-slow.csv](probes/audit_accuracy-D11-lane-rate-slow.csv)
- [audit_accuracy-D2-velocity.csv](probes/audit_accuracy-D2-velocity.csv)
- [audit_accuracy-D3-pitch.csv](probes/audit_accuracy-D3-pitch.csv)
- [audit_accuracy-D4-modifiers.csv](probes/audit_accuracy-D4-modifiers.csv)
- [audit_accuracy-D5-ratchet.csv](probes/audit_accuracy-D5-ratchet.csv)
- [audit_accuracy-D6-conditions.csv](probes/audit_accuracy-D6-conditions.csv)
- [audit_accuracy-D7-euclid.csv](probes/audit_accuracy-D7-euclid.csv)
- [audit_accuracy-D8-chords.csv](probes/audit_accuracy-D8-chords.csv)
- [audit_accuracy-D9-strum.csv](probes/audit_accuracy-D9-strum.csv)
- [audit_accuracy-E1-echoes.csv](probes/audit_accuracy-E1-echoes.csv)
- [audit_accuracy-E2-echo-slots.csv](probes/audit_accuracy-E2-echo-slots.csv)
- [audit_accuracy-F1-audition.csv](probes/audit_accuracy-F1-audition.csv)
- [audit_accuracy-F2-audition-clicks.csv](probes/audit_accuracy-F2-audition-clicks.csv)
- [audit_accuracy-results.txt](probes/audit_accuracy-results.txt)
- [audit_accuracy.cpp.txt](probes/audit_accuracy.cpp.txt)
- [audit_audibility-audition.csv](probes/audit_audibility-audition.csv)
- [audit_audibility-followup.csv](probes/audit_audibility-followup.csv)
- [audit_audibility-followupinfo.csv](probes/audit_audibility-followupinfo.csv)
- [audit_audibility-followupthree.csv](probes/audit_audibility-followupthree.csv)
- [audit_audibility-followuptwo.csv](probes/audit_audibility-followuptwo.csv)
- [audit_audibility-harness.csv](probes/audit_audibility-harness.csv)
- [audit_audibility-param-values.csv](probes/audit_audibility-param-values.csv)
- [audit_audibility-params.csv](probes/audit_audibility-params.csv)
- [audit_audibility-presets.csv](probes/audit_audibility-presets.csv)
- [audit_audibility-results.txt](probes/audit_audibility-results.txt)
- [audit_audibility-sections.csv](probes/audit_audibility-sections.csv)
- [audit_audibility.cpp.txt](probes/audit_audibility.cpp.txt)

## 5. Findings

### Critical

#### GRA-001 — Every Slide step leaves the previous note without a NoteOff: stuck notes at the MIDI output and in the audition

**Severity:** critical | **Verdict:** CONFIRMED | **Hunter:** lanes | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.cpp:1224-1262`

**Problem.** On a Slide step the engine cancels the pending NoteOffs of the sounding notes, emits a NoteOn with legato = true and overwrites currentArpNotes_ with the new note. It never emits a NoteOff for the old note, because Ruinae turns a legato NoteOn into a voice glide. Gradus has no such consumer: nothing in plugins/gradus/src reads ArpEvent::legato, and Processor::render (processor.cpp:556-583) writes a plain NoteOn. After the overwrite the old pitch is in no tracker, so releasing the keys, stopping the transport and the panic path cannot release it either. The ratchet path (line 1147) has the same hole: it cancels the offs, and fireSubStep then overwrites the tracking.

**Consequence.** Any pattern with a Slide step that moves to another pitch strands one note per slide in the instrument behind Gradus and in the audition voices, until the host sends all-notes-off. Many factory presets use kStepActive | kStepSlide (tools/gradus_preset_generator.cpp:571, 637, 686, 764).

**Evidence.** Real Gradus::Processor, 48 kHz, 1/16 at 120 BPM, keys 60 and 64, modifier lane {Active, Active|Slide}, keys released, then transport stopped: 17 NoteOns, 8 NoteOns of pitch 60 never get a NoteOff. Code: '// Do NOT emit noteOffs for currently sounding notes' and 'currentArpNotes_[0] = result.notes[0]; currentArpNoteCount_ = 1;'.

**Suggested fix.** arpeggiator_core.h: add 'void setSlideReleasesPrevious(bool on) noexcept' with a member slideReleasesPrevious_ (default false, so Ruinae keeps its voice glide and its output is unchanged). Gradus::Processor calls it with true once, in its constructor or initialize (reset() and prepare() must not clear it). In ArpeggiatorCore::fireStep, in both isSlide branches (ratchetCount > 1 at 1147 and the normal path at 1224), when the flag is on: copy currentArpNotes_ / currentArpNoteCount_ to a local array before they are overwritten; for an old pitch that is also in result.notes call releaseArpNote(old, humanizedSampleOffset, samplesProcessed, ...) BEFORE the new NoteOns; for every other old pitch call releaseArpNote(old, humanizedSampleOffset, ...) right AFTER the new NoteOns, so a mono synth sees an overlapping legato change. In the ratchet branch set currentArpNoteCount_ = 0 before the new notes are appended. MidiNoteDelay keeps input order at equal offsets, so NoteOn(new) then NoteOff(old) survives. When the output span is full, keep an unreleased old note tracked, as retainUnreleasedArpNotes does.

**Failing test.** TEST_CASE("Gradus slide step releases the previous note", "[gradus][processor][slide][stuck]") in plugins/gradus/tests/unit/processor/slide_release_test.cpp (Driver as in strum_offset_range_test.cpp): Live, tempo sync, 1/16, modifier lane length 2 {1, 5}, keys 60 and 64, 1500 blocks of 64, then release both keys and run 1500 blocks, then stop. Assert NoteOns minus NoteOffs == 0 per pitch, and that at each slide the NoteOn of the new pitch comes before the NoteOff of the old one at the same sample. Sections: single note, triad on the chord lane, ratchet 3 on the slide step, same pitch twice (NoteOff first), humanize 100 %.

**Also reported as.** measured: A Slide step never releases the note it slides from: 18 factory presets leave notes hanging. On a Slide step fireStep cancels the scheduled NoteOffs of the sounding notes, sends the new NoteOn and overwrites currentArpNotes_ with the new note. Nothing ever sends a NoteOff for the old note. The ratchet branch only cancels too. Fix proposed there: dsp/include/krate/dsp/processors/arpeggiator_core.{h,cpp}: add 'void setSlideReleasesPrevious(bool on) noexcept' (member slideReleasesPrevious_, default false so that Ruinae, which glides its own voice, is unchanged; reset() and prepare() do not clear it) and call it with true once in Gradus::Processor::initialize. In ArpeggiatorCore::fireStep, in both isSlide branches (ratchetCount > 1 and the normal path), when the flag is on: copy currentArpNotes_ and currentArpNoteCount_ to a local array before they are overwritten. For an old pitch that is also in result.notes call releaseArpNote(old, humanizedSampleOffset, samplesProcessed, outputEvents, eventCount, maxEvents) BEFORE the new NoteOns; for every other old pitch call it AFTER the new NoteOns, so a mono synth sees an overlapping legato change. In the ratchet branch set currentArpNoteCount_ = 0 before the new notes are appended. Keep an old note tracked when the output span was full (as retainUnreleasedArpNotes does).; process: A Slide step never releases the notes it slides from: the MIDI output collects stuck notes. On a Slide step the core cancels the pending NoteOffs of the sounding notes, emits legato NoteOns, and overwrites currentArpNotes_ with the new notes. The old notes get no NoteOff and are forgotten, so a later panic cannot release them either. Ruinae compensates in its own processor (routeArpSlideBatch and the arpMidiOutOpen_ ledger, processor.cpp:251-297). Gradus has no such code: Processor::render copies every arp event to the output list and never reads ArpEvent::legato, and MidiNoteDelay does not read it either. Fix proposed there: ArpeggiatorCore: add an opt-in `void setSlideReleasesPrevious(bool) noexcept` (member default false, so Ruinae is unchanged) and call it with true in the Gradus::Processor constructor. In fireStep, in the `if (isSlide)` branch (1224-1262), copy currentArpNotes_ and its count before they are overwritten. With the option on: (1) for each old pitch that is also in result.notes, emit its NoteOff through emitOrDefer at humanizedSampleOffset BEFORE the new NoteOns (MIDI has no legato, the pitch is struck again); (2) after the NoteOns, emit a NoteOff for every other old pitch at humanizedSampleOffset plus the largest strum offset, so a mono synth still sees the overlap. Do the same in the ratchet path (1147-1149): there the old notes stay in currentArpNotes_, so release them after the first sub-step's NoteOns and drop them from tracking. Keep the event order NoteOn before NoteOff at the shared sample; MidiNoteDelay's sort must stay stable.

**Verification.** Round 1, confirmed: dsp/include/krate/dsp/processors/arpeggiator_core.cpp:1224-1262 cancels the pending NoteOffs on a Slide step, emits only legato NoteOns and overwrites currentArpNotes_; the old pitch is then in neither tracker, and the panic flush (arpeggiator_core.h:1708-1739) walks only those trackers and the deferred queue, so stop or key release cannot end it. The ratchet branch (1147-1149) cancels too and appends the new note, after which fireSubStep overwrites the tracking (451-467). Gradus has no compensation: Processor::render (plugins/gradus/src/processor/processor.cpp:556-583) writes plain NoteOns, nothing in plugins/gradus/src reads ArpEvent::legato, and the audition pool gets the same unbalanced events; the same defect in Ruinae (R-113) was ruled a bug and fixed in Ruinae's own processor only, and no changelog or spec line makes it intended for Gradus. The probe agrees: specs/gradus-audit/probes/audit_accuracy-results.txt D4 (A S A R, 64 steps) shows 16 NoteOns without a NoteOff, one per slide, and B3 shows 18 of 60 factory presets with pitches that sound for ever. Two limits: the probe attributes 16 of those 18 presets to Slide, and a stranded pitch does end on most synths if the pattern strikes and releases it again later, so the permanent hang needs a pitch that is not struck again (0 to 2 pitches in the short D4 patterns, up to 13 in a preset).

### High

#### GRA-002 — An echo on a pitch the arp is playing strikes that note again at the echo's velocity, and its note-off cuts the next arp note

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** echoes | **At:** `dsp/include/krate/dsp/processors/midi_note_delay.h:258-274, 372-448`

**Problem.** MidiNoteDelay never looks at which pitches are sounding. An echo NoteOn goes out on a pitch the arp (or another echo) holds, without a NoteOff first, and every NoteOff goes out although another note on the same pitch is still open. All events have channel 0 and note id -1, so the receiver cannot tell the notes apart. At one sample the echoes are written after the arp's own NoteOn, so the quiet echo is the last strike.

**Consequence.** With the lane's default settings (1/8, 3 repeats, 50 % decay, no pitch shift) any pattern that repeats a pitch inside the echo time is damaged. One key at 1/16: each step is struck four times at one sample (velocity 100, 13, 25, 50), so a receiver that re-strikes the sounding pitch, such as Gradus's own audition pool, plays velocity 50 instead of 100. The first of four NoteOffs ends the note for a receiver that does not count. When echo and arp do not line up, the echo's NoteOff cuts the arp note struck after it.

**Evidence.** Probe on the real Processor, 120 BPM, one key held, 1/16, default echo settings, 2 s to 6 s: 132 NoteOns, all 132 on an already sounding pitch or struck together with another one, 128 NoteOffs sent while another note on the pitch was open; without echoes 0 and 0. Four keys (Up): 66 of 132 NoteOns and 64 NoteOffs. Event list of one step: 0.0 ms ON 60 v100, ON 60 v13, ON 60 v25, ON 60 v50; 75.0 ms off 60 three times; 100.0 ms off 60. Factory preset Fading Canon with C E G held: 192 of 225 NoteOns; Fifth Cascade: 102 of 335. Code: emitDueNoteOns tests only `if (echo.noteOnEmitted || echo.noteOnRemaining > t) continue;` before it writes the NoteOn. voice_allocator.h:239-243 re-strikes the same voice with the new velocity.

**Suggested fix.** midi_note_delay.h: give each pitch one owner. Add `std::array<bool, 128> arpSounding_{}`; passInput sets it on an arp NoteOn and clears it on an arp NoteOff; reset() and flushWithNoteOffs() clear the whole array (the arp can be reset without NoteOffs, and a flag left set would mute echoes for good). (1) passInput, arp NoteOn on pitch p: first emit, at `now`, the NoteOff of every pool echo with noteOnEmitted && !noteOffEmitted and note == p, and free its slot, so its later NoteOff never goes out; use the same stealLimit as the stolen echoes. (2) emitDueNoteOns, echo due on pitch p: if arpSounding_[p], remove the echo without any event (the arp note has priority; this covers the same-sample case because inputs are walked first). Otherwise, if another echo on p is sounding, emit that echo's NoteOff and free its slot, then emit the NoteOn. Of two echoes due on p at the same sample keep the one with the higher velocity. Each pitch then alternates strictly NoteOn, NoteOff. Overlaps that the arp makes by itself (gate above 100 %) pass through unchanged. Ruinae does not use this class. The block-rate reference fingerprint of scenarios with echoes changes.

**Failing test.** TEST_CASE("MidiNoteDelay: one pitch is never struck twice before it ends", "[MidiNoteDelay][overlap]") in dsp/tests/unit/processors/midi_note_delay_test.cpp. At 120 BPM feed a NoteOn 60 v100 every 5512 samples and its NoteOff 3307 samples later for 32 steps, with the step config active, Synced, noteValueIndex 10, feedbackCount 3, velocityDecay 0.5, gateScaling 1. Walk all output events in order with an open flag for pitch 60. Assert: no NoteOn while the flag is set, no NoteOff while it is clear, every arp NoteOn (v100) is present, and its next NoteOff is exactly 3307 samples later. Second section: source notes 60 and 62 alternate with a 1/16 dotted delay, so an echo NoteOff falls inside a later arp note; the same assertions per pitch. Third section: after an arp NoteOn without a NoteOff and flushWithNoteOffs(), a new note on that pitch gets its echoes once its NoteOff has passed.

**Also reported as.** measured: Echoes strike a pitch at the same sample as the arp note or another echo on it. emitDueNoteOns sends every due echo without a look at what sounds on that pitch or what else starts there at that sample. Fix proposed there: midi_note_delay.h: keep a 128-entry 'the arp note sounds' table set in passInput. emitDueNoteOns drops an echo whose pitch the arp is holding or strikes at that sample; of two echoes on one pitch the later one first sends the NoteOff of the sounding one; of two at one sample the louder one stays. passInput, on an arp NoteOn, first closes a sounding echo on that pitch.

**Verification.** Round 1, confirmed: midi_note_delay.h emitDueNoteOns tests only noteOnEmitted and noteOnRemaining, emitDueNoteOffs only the echo's own flags, and process() writes due echoes after the inputs of the same sample; processor.cpp:546-580 sends the result unfiltered on channel 0 with note id -1 and feeds the same list to the audition pool. My own probe of the real MidiNoteDelay and VoiceAllocator (120 BPM, 1/16, the lane defaults of arpeggiator_params.h:335-353) reproduced the event list: ON 60 at v100, v13, v25, v50 at one sample, three offs at 75.0 ms, the arp's off at 100.0 ms. voice_allocator.h:239-243 and 843-869 re-strike the one voice, so the audition plays velocity 50 instead of 100 and releases at 75 instead of 100 ms; of 128 NoteOns in steady state all 128 (one key) or 64 (four keys) hit a sounding pitch, and as many NoteOffs went out with another note open. No guard or ruling covers it: the 'by design' remark in audit_accuracy-results.txt:14 is only the probe author's note, and CHANGELOG.md:104 treats the same fault inside the arp as a bug that was fixed. Limits: delay steps are off until activated, echoes on other pitches are unaffected, and an external synth that stacks or counts equal pitches suffers less; I did not re-measure the two factory-preset counts, but Fading Canon (gradus_preset_generator.cpp:2917-2946) does use 6 unshifted 1/4 echoes on a 1/8 arp.

#### GRA-006 — Chord lane with Ratchet: from the second ratchet hit on, every chord note but the root plays at velocity 1

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** lanes | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.cpp:931-934, 1204-1207`

**Problem.** preAccentVelocities is filled for result.count notes before the chord expansion, when the count is still 1. The chord then grows the step to 2-5 notes, and the ratchet state copies preAccentVelocities[i] for all of them: entries 1 and up are still 0, and applyDecay floors them at 1. Range mode Skip also compacts result.notes without compacting this array.

**Consequence.** A ratcheted triad sounds as a full chord once and then as a single note: the ratchet hits lose the chord. Same in Ruinae (shared engine).

**Evidence.** Triad on 60, velocity 100, ratchet 3: '0 ON 60v100 64v100 67v100', '2000 ON 60v100 64v1 67v1', '4000 ON 60v100 64v1 67v1'. ArpMode::Chord is right (100/100 on each hit).

**Suggested fix.** ArpeggiatorCore::fireStep: in the chord expansion block (after 'result.velocities[ci] = baseVelocity;') also write preAccentVelocities[ci] = preAccentVelocities[0] for every chord note, and in the range-mapping loop, where result.velocities[writeIdx] = result.velocities[i], move preAccentVelocities[writeIdx] = preAccentVelocities[i] as well. The fix reaches Ruinae.

**Failing test.** TEST_CASE("Arp Chord Lane: ratchet sub-steps keep the velocity of every chord note", "[processors][arpeggiator_core][chord][ratchet]") in dsp/tests/unit/processors/arpeggiator_core_scalechord_test.cpp: key 60 velocity 100, chord lane Triad, ratchet 3, decay 0: all 9 NoteOns of the first step have velocity 100. Second section: accent on with 27: first hit 127 for all three notes, hits 2 and 3 at 100 for all three notes.

**Verification.** Round 1, confirmed: The snapshot preAccentVelocities is zero-initialised and filled only for result.count notes (arpeggiator_core.cpp:931-934), before the chord-lane expansion, which runs only when result.count == 1 and then raises it to the chord size (block starting "arp-chord-lane: Chord expansion", after the accent). The ratchet branch copies preAccentVelocities[i] for every ratchetNoteCount_ note (1204-1207), so entries 1 and up are 0, and fireSubStep floors them to 1 in applyDecay (430-433, used at 440-444). Nothing in between refills the array; the single-note fallback ratchetVelocity_ is used only when the count is 1, and ArpMode::Chord is right because its count is already full at the snapshot. No changelog entry or ruling found describes it as intended. Every ratcheted chord-lane step (ratchet 2 to 4, any velocity) is hit in Live and Sequencer, in Gradus and Ruinae: hits 2 to N keep only the root at its velocity, the other chord notes are sent at velocity 1; at least nine factory presets in tools/gradus_preset_generator.cpp set both lanes (e.g. Minor 7th Pulse 1800/1817, Stab Machine 1939/1950). Traced in the source, not run; the finding cites no probe file.

#### GRA-007 — Note Range mode Skip does not skip: a single out-of-range note still plays, and with a ratchet the previous step's note or MIDI note 0 plays

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** lanes | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.cpp:1049-1066, 1334-1380`

**Problem.** Skip sets result.count to 0, but no code after the range mapping handles an empty step. Without a ratchet the code falls into the 'single note path', which emits result.notes[0]: the out-of-range note that was just dropped. The single-note slide branch does the same. With a ratchet the first hit is silent, ratchetNoteCount_ becomes 0, and fireSubStep takes its single-note branch and plays ratchetNote_ of an earlier step (0 after a reset) at velocity ratchetVelocity_.

**Consequence.** Skip is a dead feature for every non-chord step. With ratchets it plays wrong notes, down to MIDI note 0. Ruinae shares the code but has no parameter for this, so its output does not change.

**Evidence.** Range 48-72, mode 2, keys 60 and 90: '6000 ON 90v90, 10800 off 90'. Ratchet 2, same keys: at the skipped step '9000 ON 60v100'. Range 48-55, keys 60 and 64, ratchet 2: '3000 ON 0v1, 9000 ON 0v1'.

**Suggested fix.** ArpeggiatorCore::fireStep: directly after the range-mapping block, if (result.count == 0), take the same path as a modifier rest: cancelPendingNoteOffsForCurrentNotes(), releaseArpNote for every current note at sampleOffset, currentArpNoteCount_ = 0, tieActive_ = false, ratchetSubStepsRemaining_ = 0, ++swingStepCounter_, consume three humanizeRng_.nextFloat(), emit kSkip with velStep, lastSkipLaneSteps_ = firedLaneSteps, return. The lanes have already advanced, so nothing else is needed.

**Failing test.** TEST_CASE("ArpeggiatorCore: range mode Skip silences an out-of-range step", "[processors][arpeggiator_core][range]") in dsp/tests/unit/processors/arpeggiator_core_scalechord_test.cpp: range 48-72, mode 2, keys 60 and 90, mode Up, 16 steps, ratchet 1 and ratchet 2: no NoteOn has a note outside 48-72, steps with key 90 give a kSkip and no NoteOn, NoteOns and NoteOffs balance per pitch. Section: the skipped step carries the Slide flag.

**Also reported as.** measured: Note Range mode Skip does not silence the step: the note plays out of range, and with a ratchet an old note or MIDI note 0 plays. Skip sets result.count to 0, but the code below treats every count that is not above 1 as a single note and sends result.notes[0], which still holds the skipped note. In the ratchet branch count 0 emits no first hit and leaves ratchetNote_ as it was, and fireSubStep then sends that old value (0 if none was played). Fix proposed there: arpeggiator_core.cpp, ArpeggiatorCore::fireStep: directly after the range mapping block, if (result.count == 0) do what the modifier rest does: cancelPendingNoteOffsForCurrentNotes(); releaseArpNote for every note in currentArpNotes_ at sampleOffset; currentArpNoteCount_ = 0; tieActive_ = false; ratchetSubStepsRemaining_ = 0; ++swingStepCounter_; consume three humanizeRng_.nextFloat(); emit kSkip with velStep and set lastSkipLaneSteps_ = firedLaneSteps when eventCount < maxEvents; return.

**Verification.** Round 1, confirmed: In arpeggiator_core.cpp:1026-1067 mode 2 only leaves writeIdx at 0 and sets result.count = 0; the emission code below is already inside the result.count > 0 branch of line 559, and nothing re-tests the count, so the 'defensive' empty branch at 1381 is not reached. Without a ratchet, count 0 falls into the single-note else (1334-1380) or the single-note slide else (1249-1261), and both send result.notes[0], which still holds the dropped note. With a ratchet the first hit is silent and ratchetNoteCount_ becomes 0 (1195), ratchetNote_ is not updated (1200), and fireSubStep takes its else for a count not above 1 (436, 460) and plays the stale ratchetNote_. The mode is reachable: kArpRangeModeId is denormalized and passed on at processor.cpp:1144, and CHANGELOG.md:343 promises that the note is dropped; only Sequencer mode and pinned steps bypass it, and the default is Clamp. The probe agrees (audit_accuracy-results.txt:1774-1779): in Skip all out-of-range steps sound (13 of 13 for 60 to 71 at ratchet 1), and at ratchet 3 note 48 gives note 0. Skip does work for chords that keep at least one note, so it is the single-note case, the normal one, that is dead.

#### GRA-008 — Lane Swing at lane speed 1x plays the even steps twice and never plays the odd ones

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** lanes | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.cpp:630-684`

**Problem.** Lane swing moves the accumulator thresholds to 1 + s and 1 - s, but a lane is only read once per arp step. At speed 1 the first tick leaves accum = 1 < 1 + s, so step 0 is read again; the second tick gives accum = 2, which passes 1 + s and then 1 - s, so the lane jumps over step 1. Whether the exact equality (2 - (1 + s)) >= (1 - s) holds depends on float rounding, so a few percentages behave differently again: there swing has no effect except that step 0 is doubled once and the lane runs one step late for good.

**Consequence.** The smallest swing on a lane at its default speed halves the pattern: every second velocity, pitch, modifier, chord or sequencer note is lost. Factory presets set lane swing (tools/gradus_preset_generator.cpp:2357, 2603, 2671). Lane 9 (sequencer notes) uses the same code, so the programmed melody loses notes. Ruinae shares the code but has no parameter for this, so its output does not change.

**Evidence.** Pitch lane 0..7 at 1x: swing 1, 10, 25, 50 and 75 % all play '0 0 2 2 4 4 6 6'; swing 20 and 66 % play '0 0 1 2 3 4 5 6 7'. 60 of the 75 whole percentages never play some step. At 0.5x with 60 %: '0 0 0 0 2 2 2 2'.

**Suggested fix.** ArpeggiatorCore::fireStep, advanceLaneBySpeed (and advanceLaneDefensive): quantise the swing to whole arp steps and keep the short half at least one arp step long. With 'speed' after the curve: const float sw = std::clamp(std::round((1.0f + swing) / speed) * speed - 1.0f, 0.0f, std::max(0.0f, 1.0f - speed)); use 1 + sw and 1 - sw as the thresholds, compare with accum + 1e-4f >= threshold, and store accum = std::max(0.0f, accum - threshold), so rounding cannot decide. Then swing at 1x and above leaves the lane unchanged (a lane cannot change between two arp steps), and at 0.5x a swing of 25 % or more gives 3 + 1 steps with no step lost. The pair still takes 2 / speed arp steps.

**Failing test.** TEST_CASE("ArpeggiatorCore: lane swing never drops or repeats a cycle of lane steps", "[processors][arpeggiator_core][lanes][swing]") in dsp/tests/unit/processors/arpeggiator_core_lanes_test.cpp: one held key, pitch lane length 8 with values 0..7. For every swing 0..75 % in 1 % steps: at 1x the NoteOn sequence is exactly 0..7 repeated; at 0.5x each value appears in order, at least once per cycle, and one cycle takes 16 arp steps; at 0.5x and 50 % the run lengths are 3,1,3,1.

**Also reported as.** lit-rhythm: Lane Swing does not swing at the default 1x lane speed: it skips every second lane step and doubles the others. A lane is read once per arp step, so it can only advance on a whole arp step. advanceLaneBySpeed adds `speed` per arp step and advances when the accumulator reaches 1 + swing (even lane steps) or 1 - swing (odd lane steps). At 1x the accumulator after the first arp step (1.0) is below 1 + swing, and after the second (2.0) it passes both thresholds, so the lane advances twice at once: every odd lane step is never read. Any swing value above 0 does the same, so the knob has no amount. The comparison has no tolerance: at 15 of the 75 whole percent values (7, 8, 18-21, 43-45, 66-71) 2 - (1 + s) rounds just below 1 - s, and then the lane only starts one step late and does not swing at all. At 0.5x a swing of 60 or 75 % skips every odd step too. At 2x swing has no effect, except a one-step offset at the rounding values. In the published sense swing is a long:short ratio of two successive units that both sound; here one of them has length 0. Fix proposed there: dsp/include/krate/dsp/processors/arpeggiator_core.cpp, both copies of the lane advance (advanceLaneBySpeed in fireStep, line 631-684, and the defensive branch, line 1388-1410): replace the two threshold expressions by `const float longPart = std::max(1.0f, std::min(1.0f + swing, 2.0f - speed)); const float shortPart = 2.0f - longPart;` with `speed` the value after the speed curve, use longPart for an even counter and shortPart for an odd one, compare with `while (accum >= threshold - 1.0e-4f)`, and after the subtraction set accum to 0 when std::abs(accum) < 1.0e-4f. The short part then never falls below one arp step at speeds up to 1x. Tried on a copy of the file: at 1x and 2x every swing value plays the same as swing 0 (an arp step cannot be divided by a lane), at 0.5x every value gives 3:1 (0001222344456667), at 0.25x the ratio grows from 5:3 to 7:1, and no lane step is skipped at 0.25x, 0.5x or 1x. Needs a user ruling because the knob is then without effect at 1x and above: say so in the tooltip and in MANUAL.md line 159. The two factory presets named above change sound; goldens with lane swing must be reviewed.; measured: Lane Swing is an on/off switch that repeats one lane step and drops the next; its amount does nothing at lane speed 1x. The swing changes the accumulator threshold to 1 + s and 1 - s, but at lane speed 1x the accumulator only moves by 1 per arp step. The long half therefore always takes two steps and the short half falls into the same step as the next advance. Any amount gives the same jump pattern. Fix proposed there: arpeggiator_core.cpp, fireStep, advanceLaneBySpeed (and advanceLaneDefensive): quantise the swing to whole arp steps and keep the short half at least one arp step long. After the curve has set 'speed': const float sw = std::clamp(std::round((1.0f + swing) / speed) * speed - 1.0f, 0.0f, std::max(0.0f, 1.0f - speed)); use 1 + sw and 1 - sw as the thresholds. A lane cannot change between two arp steps, so at 1x and above the lane then plays straight, and below 1x the amount gives unequal step counts with no value lost.

**Verification.** Round 1, confirmed: fireStep reads each lane once and then calls advanceLaneBySpeed once per arp step (arpeggiator_core.cpp:600-684); it adds speed to accum and loops while accum >= 1 + s or 1 - s, so at speed 1 the first step leaves 1 < 1 + s and the second passes both thresholds and advances the lane twice. A float32 replay of that loop gives 0 0 2 2 4 4 6 6 for 60 of the 75 whole percentages; for 7, 8, 18-21, 43-45 and 66-71 rounding gives 0 0 1 2 3 ..., as the finding says, and 0.5x at 60 and 75 % gives 0 0 0 0 2 2 2 2. Nothing guards it: processor.cpp:1119-1126, 1169 and 1233 pass the ten parameters straight to setLaneSwing, which only clamps and divides by 100 (arpeggiator_core.h:923-926). It is not a documented decision: docs/index.html:90 and CHANGELOG.md:338 promise that odd and even steps alternate between long and short, not that odd steps vanish. Every second lane value (pitch, sequencer note, velocity, chord) is lost at the default lane speed for most swing amounts, and factory presets set lane swing (gradus_preset_generator.cpp:2350-2358, 2603, 2671), so high holds although swing is 0 by default.

#### GRA-009 — Markov: sending unheld degrees to the nearest held one destroys the preset chains; Jazz and Classical on a triad in the default scale play the top key 85 % of the time

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** lit-generative | **At:** `dsp/include/krate/dsp/primitives/held_note_buffer.h:729-751`

**Problem.** advanceMarkov samples one of 7 degrees and, when that degree is not held, moves the whole probability of that column to the nearest held degree (lower one on a tie) and continues the chain from there. All five matrices themselves are sound: rows sum to 1, every cell is above 0, so the chains are irreducible and aperiodic. The mapping makes a different chain. In Chromatic (the default scale) 3 keys are degrees 0 to 2, so columns IV to vii all land on the highest key. In a real scale the strongest move of a row turns into a self-loop or goes to the wrong note: in Classical the IV to V move (0.60) becomes IV to IV when V is not held.

**Consequence.** The presets lose the character that the manual promises ('follow common jazz voice-leading patterns'). Jazz and Classical on C E G in Chromatic are nearly the same one-note drone. In C major, Classical on C F A plays F 69 % of the time and on D F A plays F 65 %; on G B D, Jazz and Classical hardly play B (5 %) and mostly alternate D and G. Uniform is not 'equivalent to Random': 14 / 14 / 71 %. Setting a column of a held note to 0 in the editor does not silence that note, because its neighbours' probability still lands on it.

**Evidence.** Code: `const int dist = std::abs(d - targetDegree); if (dist < bestDistance) { ... pickIdx = held; bestDegree = d; }` then `lastMarkovDegree_ = nextDegree`. Measured with the real NoteSelector, 100000 steps, and equal to the stationary distribution computed from the matrices. Chromatic, keys 60 64 67: Jazz 0.053 / 0.099 / 0.848, repeats 73 %, longest run 61; Classical 0.095 / 0.055 / 0.850, repeats 73 %, longest run 61; Ambient 0.198 / 0.119 / 0.683; Uniform 0.143 / 0.141 / 0.716. Chromatic, 4 keys: top key Jazz 0.71, Classical 0.76. Mean run on the top key in Jazz: 1 / (1 - 0.85) = 6.7 steps. C major, computed: Classical on C F A 0.196 / 0.688 / 0.116, repeats 53 %; Jazz on D G B 0.452 / 0.498 / 0.050, a b a patterns 56 %. All seven degrees held, the chain is right: Jazz pi = 0.23 0.14 0.07 0.15 0.23 0.13 0.05, mean return to I 4.3 steps, repeats 6 %.

**Suggested fix.** held_note_buffer.h, NoteSelector::advanceMarkov: let the chain run silently through degrees that are not held (a censored, or watched, chain) instead of moving their probability. Put the row sampling (rowSum, cumulative search, and the all-zero-row fallback) in a loop of at most 64 draws: int degree = currentDegree; for (int t = 0; t < 64; ++t) { degree = sample(row degree); if (heldNotesByDegree[degree] >= 0) break; }. nextDegree = degree. Keep the nearest-held-degree code only as the fallback when 64 draws find no held degree (a user matrix whose chain is caught in an unheld absorbing state; the existing test 'Markov nearest-degree fallback when degree not held' is such a case and stays green). The held notes then keep exactly the proportions they have in the full chain. Do not merely renormalise the row over the held columns: computed, that makes Minimal repeat 96 % of the steps on C E G in C major and Classical alternate (a b a 62 %); the censored chain gives 77 % and 21 % repeats. With all 7 degrees held exactly one number is drawn per step, so that output does not change. This one rule also covers the 5 and 6 degree scales. The bug hunter's column-limiting fix for Chromatic is an alternative that leaves the 7-degree scales wrong. Shared with Ruinae, whose mode list stops at 9, so only Gradus is affected. Correct the 'nearest' sentences in MANUAL.md.

**Failing test.** TEST_CASE("NoteSelector - Markov keeps the chain's proportions when degrees are not held", "[note_selector_markov]") in dsp/tests/unit/primitives/held_note_buffer_test.cpp, seed 42, mode Markov, octave range 1, 20000 steps, margin 0.03. Chromatic, keys 60 64 67: Jazz shares 0.52 / 0.32 / 0.16 (today 0.05 / 0.10 / 0.85), Uniform 0.333 each (today 0.14 / 0.14 / 0.72). Major, root 0, keys 60 65 69, Classical: 0.48 / 0.35 / 0.17 (today 0.20 / 0.69 / 0.12). Major, all seven degrees, Jazz: 0.23 0.14 0.07 0.15 0.23 0.13 0.05 (green today, must stay). Use getMarkovPresetMatrix from markov_matrices.h; if that header may not be included in a primitives test, put the case in dsp/tests/unit/processors/markov_matrices_test.cpp.

**Sources.** Y. Q. Zhao, GTH Algorithm, Censored Markov Chains, and RG-Factorization, 2021, arXiv:2101.11657, Definition 3.1 and Lemma 3.1: the chain watched only on a subset E is again a Markov chain, irreducible if the full one is, with stationary vector pi_j / sum over E of pi_k; F. Pachet, P. Roy, B. Carre, Assisted music creation with Flow Machines: towards new categories of new, 2020, arXiv:2006.09232, section 2.2: forbidden events are filtered out and probabilities are propagated back to ensure unbiased sampling; they are not given to a neighbouring state; V. Dawin and D. Volchenkov, Markov chain analysis of musical dice games, 2010, arXiv:1004.4198, sections 2 to 4, eqs. (6) and (9): the stationary distribution and first-passage times carry the tonal hierarchy of a note chain

**Also reported as.** modes: Markov with the default scale (Chromatic) or a 5 or 6 note scale gives all surplus matrix columns to the highest held note. With Chromatic (the default scale) n held notes take degrees 0 to n-1, but the next degree is sampled from all 7 columns. Columns n to 6 have no held note, and the nearest-degree fallback always maps them to degree n-1, the highest key. The same happens with the pentatonic, blues and whole-tone scales, whose degrees 5 and 6, or 6, do not exist at all. Fix proposed there: held_note_buffer.h, advanceMarkov: compute the number of columns that exist, `degrees` = min(size, 7) for Chromatic, else min(degree count of the scale, 7) (detail::kScaleIntervals[scale].degreeCount in scale_harmonizer.h). Use `degrees` instead of kMarkovMatrixDim in the rowSum loop, in the cumulative loop and in the all-zero fallback `rng_.next() % degrees`; the existing normalisation by rowSum then spreads the probability over the real columns. Also clamp currentDegree to degrees - 1, because keys can be released or the scale changed since lastMarkovDegree_ was stored. Keep the nearest-degree fallback for a degree that exists in the scale but is not held (documented). 7-degree scales and 7 held keys do not change.

**Verification.** Round 1, confirmed: held_note_buffer.h:668-673 maps n held keys to degrees 0..n-1 in Chromatic, :702-726 still samples all 7 columns, and :729-751 gives every unheld column to the nearest held degree and stores that degree as the chain state; processor.cpp:1071-1085 feeds this path directly and arpeggiator_params.h:184 makes Chromatic the default, with no guard. I recomputed the stationary shares from markov_matrices.h: Chromatic triad Jazz 0.053/0.100/0.847 and Classical 0.095/0.055/0.850 with 73 % repeats, Uniform 0.143/0.143/0.714; the repo probe agrees (audit_accuracy-results.txt:1353, 1361: 84.6 % top key, longest repeat 60). The nearest-held rule itself is a documented decision (CHANGELOG.md:308, test held_note_buffer_test.cpp:1388), but its result contradicts the promises 'Uniform = equivalent to Random' and the recipe 'select Jazz and hold a chord' (MANUAL.md:297-330, 388), which names no scale and so runs in the default Chromatic. In 7-note scales the effect is real but depends on the chord: C F A Classical 0.196/0.688/0.116 and G B D Jazz 0.452/0.498/0.050 as claimed, while C E G in C major stays balanced (Jazz 0.365/0.278/0.357, 28 % repeats), so 'destroys the preset chains' is too strong there and that part alone would be medium. Only held notes are ever played and timing is unaffected; high rests on the default-scale case, where the mode is close to a one-note drone.

#### GRA-010 — Quantize In sends the key one semitone below the root 11 semitones down instead of 1 in 10 of the 15 scales

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** lit-harmony | **At:** `dsp/include/krate/dsp/core/scale_harmonizer.h:389-401`

**Problem.** buildReverseLookup measures the distance around the octave circle, so for offset 11 (one semitone below the root) degree 0 wins, either as the nearest note or as the tie with the 7th at offset 10 (the earlier degree is kept). quantizeToScale then subtracts linearly: diff = nearestOffset - offset = 0 - 11 = -11. It lands on the root of the octave below, not on the root one semitone above nor on the lower neighbour that its own contract asks for ('When equidistant between two scale notes, rounds down (toward the lower note)').

**Consequence.** With Quantize In on and Natural Minor, Dorian, Mixolydian, Phrygian, Locrian, Major Pentatonic, Minor Pentatonic, Blues, Whole Tone or Diminished (H-W), 1 of the 12 keys plays almost an octave too low: B4 in C Natural Minor plays C4. The note also changes its place in the sorted held notes, so Up, Down and the other ordered modes play another order. Factory presets with these scales and Quantize In on are affected (for example Acid Bubbles, Acid Hypnotic, Spice Evolver, Chaos Garden, Jazz Improv).

**Evidence.** scale_harmonizer.h:399 'int diff = nearestOffset - offset;  // snap direction: negative = down, positive = up'. Measured with the header, key C, MIDI 60..71: Natural Minor 60 60 62 63 63 65 65 67 68 68 70 60; Blues 60 60 63 63 63 65 66 67 67 70 70 60. ArpeggiatorCore with Natural Minor, Quantize In on and noteOn(71): NoteOn 60. The existing tests never quantise offset 11 in these scales.

**Suggested fix.** dsp/include/krate/dsp/core/scale_harmonizer.h, ScaleHarmonizer::quantizeToScale: keep the Chromatic early return, then replace the lookup with a linear search that tries the lower note first: for (int d = 0; d <= 6; ++d) { if (getScaleDegree(midiNote - d) >= 0) return midiNote - d; if (getScaleDegree(midiNote + d) >= 0) return midiNote + d; } return midiNote; . Leave buildReverseLookup and calculate() alone: calculate() only uses a relative shift and is right at offset 11.

**Failing test.** TEST_CASE("ScaleHarmonizer quantizeToScale never moves a note more than 2 semitones", "[scale-harmonizer]") in dsp/tests/unit/core/scale_harmonizer_test.cpp: for all 15 non-chromatic scales, all 12 keys and MIDI notes 12..115, abs(quantizeToScale(n) - n) <= 2 and getScaleDegree(result) >= 0; and with key C, 71 gives 70 in NaturalMinor, Dorian, Mixolydian, Phrygian, Locrian, MinorPentatonic, Blues, WholeTone and DiminishedHW, and 72 in MajorPentatonic.

**Sources.** Lipyanskiy, Harmony and Duality: An introduction to music theory, arXiv:2309.10719v4, 2026, section 3.4 'Playing Outside' and Figure 12: a note outside the pentatonic scale is a semitone from a scale note and resolves to that neighbouring key (B to A#; A to G# or A#), never to the same pitch class in another octave. Full text read.

**Also reported as.** lanes: Scale Quantize Input moves some keys down almost an octave: B in C minor becomes the C 11 semitones below. The reverse lookup measures the distance around the octave, so pitch class 11 is matched to degree 0 (one semitone above, in the next octave). quantizeToScale then computes diff = nearestOffset - offset = 0 - 11 = -11 instead of +1. Every scale without the major seventh is affected. Fix proposed there: ScaleHarmonizer::quantizeToScale: search outward instead of using the octave-blind lookup: for (int d = 0; d <= 6; ++d) { if (getScaleDegree(midiNote - d) >= 0) return midiNote - d; if (getScaleDegree(midiNote + d) >= 0) return midiNote + d; } return midiNote. This keeps the documented rule (nearest, a tie goes down), so B in C minor becomes Bb and B in C major pentatonic becomes the C above. Leave buildReverseLookup and calculate() alone: calculate() only uses the degree for a relative shift. The caller already clamps to 0..127. The fix reaches Ruinae.

**Verification.** Round 1, confirmed: buildReverseLookup uses a circular distance and keeps the earlier degree on a tie (dsp/include/krate/dsp/core/scale_harmonizer.h:149-159), so offset 11 maps to degree 0 in the 10 scales whose table (lines 100-133) has no interval 11; quantizeToScale then subtracts linearly (line 399) and returns note - 11. Compiling the header and running all 16 scales in C gives 71 -> 60 in exactly those 10 scales and no error above 1 to 2 semitones on any other key. ArpeggiatorCore::noteOn feeds that value straight into the held notes (dsp/include/krate/dsp/processors/arpeggiator_core.h:363-371, only a 0..127 clamp), reached from Processor::onNoteOn (plugins/gradus/src/processor/processor.cpp:400) with the toggle applied at processor.cpp:1071-1075. Nothing guards it, the function's own contract (nearest note, a tie goes down) contradicts it, the ruling tables and changelogs do not mention it, and the existing tests never quantise offset 11 in these scales. The toggle is off by default and only 1 key in 12 is hit, but 10 factory presets ship with it on in an affected scale (tools/gradus_preset_generator.cpp:665, 715, 751, 787, 841, 1281, 1326, 2053, 2227, 2785), and correcting out-of-scale keys is the feature's only job.

#### GRA-011 — Range Mode Wrap folds by the width of the range, not by octaves, so the folded notes are wrong pitch classes

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** lit-harmony | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.cpp:1040-1045`

**Problem.** An out-of-range note is mapped with a modulo of span = hi - lo + 1. This keeps the pitch class only when the span is a multiple of 12. An inclusive range of whole octaves (36..60, 24..48) has a span of 25, so every fold moves the note by 25 semitones, two octaves plus a semitone. Any other range transposes by its own arbitrary width.

**Consequence.** In Wrap mode every folded note is a wrong note, normally outside the scale and the played chord. With the range of the factory preset Bass Register Lock (24..48, Wrap, 4 octaves) a held E (52) plays 27, 39, 26, 38 (D# and D) and never an E. CHANGELOG and tooltip promise that the note is 'folded back'.

**Evidence.** arpeggiator_core.cpp:1033 'const int span = hi - lo + 1;' and :1042 'int offset = ((note - lo) % span + span) % span;'. Measured on ArpeggiatorCore: held 52, E Phrygian, mode Up, 4 octaves, range 24..48 Wrap: NoteOn 27, 39, 26, 38, 27 (unfolded: 52, 64, 76, 88, 52). tools/gradus_preset_generator.cpp:2511 'setNoteRange(p.state, 24, 48, kRangeWrap);'.

**Suggested fix.** dsp/include/krate/dsp/processors/arpeggiator_core.cpp, fireStep, case 0 (Wrap): fold by octaves: while (note > hi) note -= 12; while (note < lo) note += 12; if (note > hi) note = std::clamp(original, lo, hi); (the last line only matters for a range narrower than 12 semitones with no such pitch class in it; keep the unfolded note in 'original'). span is then unused, remove it. Add a CHANGELOG line, because Bass Register Lock changes its sound.

**Failing test.** TEST_CASE("ArpeggiatorCore: Range Wrap folds by octaves and keeps the pitch class", "[arpeggiatorcore][range]") in dsp/tests/unit/processors/arpeggiator_core_scalechord_test.cpp: Chromatic, mode Up, octave range 4, held 52, setRangeLow(24), setRangeHigh(48), setRangeMode(0), 4 steps: every NoteOn lies in 24..48 and has note % 12 == 4. Repeat with range 36..55 and held 60, 64, 67: the pitch classes stay {0, 4, 7}. With range 60..64 and held 67 the note stays inside 60..64.

**Sources.** Lipyanskiy, Harmony and Duality: An introduction to music theory, arXiv:2309.10719v4, 2026, section 3.2 'Chords' at Figure 7: 'Harmonically these are equivalent - we are always free to move any note by octaves'; moving by another interval changes the harmony. Full text read.

**Also reported as.** measured: Note Range mode Wrap changes the pitch class unless the range is a whole number of octaves wide. Wrap folds the note by the width of the range (hi - lo + 1), not by octaves. Fix proposed there: arpeggiator_core.cpp, ArpeggiatorCore::fireStep, case 0 (Wrap): keep 'const int original = note;' then 'while (note > hi) note -= 12; while (note < lo) note += 12; if (note > hi) note = std::clamp(original, lo, hi);' (the last line is only for ranges narrower than an octave that do not contain the pitch class). Remove the unused span.

**Verification.** Round 1, confirmed: ArpeggiatorCore::fireStep, case 0, maps an out-of-range note with ((note - lo) % span + span) % span and span = hi - lo + 1 (arpeggiator_core.cpp:1033, 1040-1045), so the pitch class survives only when the move is a multiple of 12; nothing in the range block corrects the note, and only pinned steps, Sequencer mode and the full 0..127 range bypass it (line 1031). No comment, changelog entry or ruling found documents a modulo by range width; CHANGELOG.md:343 and the tooltip (editor.uidesc:553) say the note is folded back. The probe agrees: with chromatic input 48 to 72, range 60..71 Wrap changes no pitch class, while 55..67 changes 12, which is every note outside the range, for example 48 gives 61 (audit_accuracy-results.txt:1762-1765); recomputing the finding's example by hand gives the same 27, 39, 26, 38 (not run). Wrap is not the default (Clamp, arpeggiator_params.h:248) and a range must be set, but then most folded notes are wrong, and the factory preset Bass Register Lock (gradus_preset_generator.cpp:2511, 24..48, 4 octaves) hits it with ordinary mid-keyboard input; the other Wrap preset, Fifth Cascade (36..96, line 2879), rarely leaves its range.

#### GRA-013 — A loop wrap inside a host block plays the downbeat twice: once from the running pattern and again when the jump is seen in the next block

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `plugins/shared/src/processor/host_transport.h:70-143`

**Problem.** HostTransport sees a loop only from the NEXT call's position (looped()). When the host wraps inside a block, the engine renders the whole block as if the song ran on, so it fires the step on the loop end, which is the downbeat. The next call then reports a position below the previous end, actOnHostCallFacts calls notifyTransportLoop, and processBlockImpl sends NoteOffs, resets the lanes and sets firstStepPending_, which fires step 0 at once at the block start, off the grid. ProcessContext's cycleStartMusic / cycleEndMusic, which give the wrap sample in advance, are never read.

**Consequence.** With a host that does not cut its block at the loop point, each such wrap gives a flam: the next note of the old pattern on the beat, cut off after a part of a block, then step 0 late by up to one block. Live and Sequencer are both hit.

**Evidence.** Measured (A4), loop 0 to 4 beats, 120 BPM, 512-sample blocks: 10 jumps, 5 of them inside a block, 'steps lost 0 + extra off the grid = 5' (got 168 steps, expected 163), each extra step 256 samples after the downbeat; the same for Live and Sequencer, 1/16 and 1/8T, swing 0 and 50 %. With the wrap at a block start the same probe gives 0 extra. Code: 'return ctx_.projectTimeMusic < prevEnd - halfSample;' and 'firstStepPending_ = true;' (arpeggiator_core.cpp:109). grep for cycleStart, cycleEnd and kCycle in plugins/*/src finds no use.

**Suggested fix.** Cut the call at the wrap. (1) host_transport.h, HostTransport::begin: when playing with a valid position and state has kCycleValid and kCycleActive, cycleEndMusic > cycleStartMusic and projectTimeMusic < cycleEndMusic, set wrapOffset_ = llround((cycleEndMusic - projectTimeMusic) * 60 / tempo * sampleRate) and cycleLength_ = cycleEndMusic - cycleStartMusic; keep it only if 0 < wrapOffset_ < numSamples, else wrapOffset_ = 0 (none). Add 'std::size_t wrapOffset() const'. In at(offset, length): when wrapOffset_ > 0 and offset >= wrapOffset_, subtract cycleLength_ from projectTimeMusic and recompute transportPositionSamples with ppqToSamples. In looped(): subtract the previous call's cycleLength from prevEnd when that call wrapped (store prevWrapped_ / prevCycleLength_ in begin), so the next call is not taken for a second loop. reset() clears the new members. (2) plugins/gradus/src/processor/processor.h/.cpp: give the slice handler 'std::size_t nextCut(std::size_t from) const noexcept' (the wrap offset when it is > 0 and >= from, else SIZE_MAX) and 'void onCut(std::size_t) noexcept' that calls arpCore_.notifyTransportLoop(); renderSliced already calls both when they exist. The slice after the cut then starts at the cycle start and fires step 0 exactly there. A host that sends no cycle data keeps today's behaviour. Only Gradus defines nextCut for this, but at() and looped() are shared: run the Ruinae loop tests too.

**Failing test.** TEST_CASE("Gradus: a loop wrap inside a block plays the downbeat once", "[gradus][processor][transport][loop]") in plugins/gradus/tests/unit/processor/transport_loop_wrap_test.cpp (add it to the CMake list): 48 kHz, 120 BPM, 512-sample blocks, cycle 0 to 4 beats with kCycleValid | kCycleActive set, position folded by 4 beats after each wrap, 8 loops, five held keys, mode Up, 1/16. Assert that every NoteOn lies within 1 sample of a multiple of 6000 samples of stream time, that there are exactly 16 NoteOns per loop, and that the first NoteOn of each loop is the lowest key. Repeat in Source Sequencer. Today each wrap inside a block adds one NoteOn off the grid.

**Verification.** Round 1, confirmed: HostTransport::at() (plugins/shared/src/processor/host_transport.h:119-128) extrapolates the position linearly through the whole call, and looped() (:131-139) compares only the next call's ppq with the previous call's end, so the block that holds the wrap fires the step on the loop end as if the song ran on. The next call reaches notifyTransportLoop (plugins/gradus/src/processor/processor.cpp:338-340), and dsp/include/krate/dsp/processors/arpeggiator_core.cpp:93-113 and 134-139 send the NoteOffs, reset the lanes and restart the step clock, which fires step 0 at offset 0 of that block even with host sync. No guard exists: cycleStartMusic / cycleEndMusic are read nowhere in the plugins' src, and the VST3 SDK (extern/vst3sdk/pluginterfaces/vst/ivstprocesscontext.h, comment above ProcessContext) says that splitting a block at a cycle jump 'is not mandatory', so such a host is conformant; no changelog, spec 142 or fix-plan ruling covers it (only the immediate step 0 at a jump is intended). The probe source (audit_accuracy.cpp.txt:551-563) folds the position correctly and its CSV shows 168 steps for 163 expected (1/16) and 127 for 122 (1/8T), in both sources, with 5 extra steps for the 5 wraps inside a block. Limits: one extra NoteOn per such wrap, late by less than one block (256 samples = 5.3 ms in the probe), when a step lies on the loop end; hosts that split at the loop point are not hit, and which DAWs do not split was not tested.

#### GRA-014 — Gravity mode plays one held note for ever

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `dsp/include/krate/dsp/primitives/held_note_buffer.h:612-632`

**Problem.** advanceGravity picks the held note nearest to the last one without excluding that note, so the distance is 0 and it picks the same note again.

**Consequence.** The mode is a repeated single note (with octaves, one pitch class), whatever is held. Two factory presets, Key-Locked Wander and Fading Canon, play one pitch class.

**Evidence.** Code: 'int d = std::abs(static_cast<int>(pitched[i].note) - lastGravityNote_); if (d < bestDistance)'. Measured (C2): triad, 20000 steps: 60:100.0% 64:0.0% 67:0.0%, entropy 0 bits; scale C4 to C5: 7 of 8 keys never played. Through the plugin with a 4-note chord: 2 distinct pitches against 8 in the other modes; Key-Locked_Wander plays only 59 and 71, Fading_Canon only 48 and 60.

**Suggested fix.** held_note_buffer.h, NoteSelector: visit every held note once per pass, nearest first. Add 'std::array<bool, 128> gravityVisited_{}', cleared in reset(). In advanceGravity with lastGravityNote_ >= 0, choose the held note with the smallest distance among those not visited and not equal to lastGravityNote_ (lower pitch on a tie). If there is none, clear gravityVisited_, mark lastGravityNote_ visited and choose again; with one held note pick that note. Mark the pick as visited. Excluding only the last note is not enough: 60 64 67 would then alternate 64 and 67.

**Failing test.** TEST_CASE("NoteSelector - Gravity visits every held note, nearest first", "[note_selector_gravity]") in dsp/tests/unit/primitives/held_note_buffer_test.cpp: hold 60, 64, 67, mode Gravity, octave range 1; the first 9 notes are 60 64 67 64 60 64 67 64 60. Section: 48 50 55 62 64 69 71, 70 steps, each key played at least 5 times and never twice in a row. Section: one held key repeats.

**Also reported as.** modes: Gravity mode plays the lowest held note for ever. advanceGravity looks for the held note nearest to lastGravityNote_ and does not exclude that note itself. The last played note is still held, so its distance is 0 and it always wins. The first pick is the lowest held note, so that note is repeated until it is released. No test covers the mode. Fix proposed there: held_note_buffer.h, NoteSelector: excluding only the last note is not enough (60 64 67 would then alternate 64 67 for ever, because 67 is nearer to 64 than 60 is). Visit every held note once per pass, nearest first: add a member `std::array<bool, 128> gravityVisited_{}`, cleared in reset(). In advanceGravity: if lastGravityNote_ < 0 pick index 0. Otherwise choose the held note with the smallest distance to lastGravityNote_ among those that are not visited and are not lastGravityNote_ (lower pitch on a tie, as now). If there is none, the pass is complete: clear gravityVisited_, mark lastGravityNote_ as visited, and choose again; with one held note pick that note. Mark the pick as visited and store it in lastGravityNote_. Keys 60 64 67 then give 60 64 67 64 60 64 67 64 60. Keep the octave stepping as it is, except where the finding on Octave Mode changes it. Regenerate any golden output that contains Gravity.; lit-generative: Gravity: a nearest-neighbour rule that does not exclude the current note never moves. advanceGravity picks the held note with the smallest distance to lastGravityNote_. That note is still held, so its own distance 0 always wins. The first pick is the lowest key. As a chain this is a single absorbing state. Fix proposed there: held_note_buffer.h, NoteSelector::advanceGravity: take the nearest held note that was not yet visited in this pass and is not the last one; when all are visited, clear the marks, mark the last note and choose again; with one held note pick it. Member std::array<bool, 128> gravityVisited_{}, cleared in reset(). Excluding only the last note is not enough: the two closest keys would then alternate for ever (60 64 67 gives 60 64 67 64 67 ...). Same defect as the finding 'Gravity mode plays the lowest held note for ever' in modes.json; fix it once.

**Verification.** Round 1, confirmed: In Live, ArpeggiatorCore::fireStep takes its note from selector_.advance(heldNotes_) (dsp/include/krate/dsp/processors/arpeggiator_core.cpp:556), and advanceGravity (dsp/include/krate/dsp/primitives/held_note_buffer.h:612-634) stores the un-octaved pick in lastGravityNote_ and then searches all held notes with no exclusion, so the last note wins at distance 0 as long as it is held. The first pick is the lowest key, and every reset() (retrigger, transport start, mode change; line 341) returns to the lowest key, so the selector moves only when the sounding key is released; Octave Range adds octaves of the same pitch class. No guard, test or ruling covers it, and it contradicts the promise of 'smooth stepwise motion through chords' (plugins/gradus/CHANGELOG.md:342); the rule text itself ('closest to the last played note') leaves the degenerate case open. The probe agrees through the real processor: specs/gradus-audit/probes/audit_accuracy-results.txt:1545 shows 1 distinct pitch of 3 held over 64 steps, and audit_audibility-presets.csv rows 49 and 58 show two pitches an octave apart for Key-Locked Wander and Fading Canon. Two more factory presets set the mode (tools/gradus_preset_generator.cpp:2576 Full Kitchen Sink, 2645 Cascading Harp), where the chord lane hides the fixed root; Sequencer mode does not use the selector and is unaffected.

#### GRA-015 — The five MIDI Delay factory presets store the normalized gate scale as the real multiplier: echoes shrink to 1 to 30 ms

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `tools/gradus_preset_generator.cpp:441-452`

**Problem.** setMidiDelayStep writes its normalized argument into the state field that holds the plain multiplier 0.1 to 2.0. '1.0x' (0.474) is then played as 0.474x and compounds with every repeat.

**Consequence.** Dotted Echo, Fading Canon, Fifth Cascade, Scatter Delay and Octave Rain have echoes that turn into clicks.

**Evidence.** Code: 's.arp.midiDelayGateScaleSteps[step] = std::clamp(gateScaleNorm, 0.0f, 1.0f);'. Measured mean note length as shipped and with a gate scale of 1.0x: 107 / 272, 85 / 384, 91 / 365, 64 / 125 and 21 / 88 ms; shortest echoes 31, 2, 7, 29 and 1 ms.

**Suggested fix.** gradus_preset_generator.cpp, setMidiDelayStep: store 0.1f + std::clamp(gateScaleNorm, 0.0f, 1.0f) * 1.9f; generate the five presets of 'Arp v1.7' again.

**Failing test.** TEST_CASE("Gradus MIDI Delay presets keep their written gate scale", "[gradus][preset][delay]") in plugins/gradus/tests/unit/vst/factory_preset_load_test.cpp: load Dotted_Echo, one key, 120 BPM: each echo lasts 300 ms within 1 ms.

**Also reported as.** echoes: The five MIDI Delay factory presets store the normalized gate scale as the real one: echoes shrink to a few milliseconds. setMidiDelayStep takes a normalized gate scale and stores it unconverted, but the state field holds the real factor (0.1 to 2.0). Each preset passes (x - 0.1) / 1.9, so 1.0x becomes 0.474x and 0.9x becomes 0.421x. The factor applies again at every repeat. Fix proposed there: tools/gradus_preset_generator.cpp, setMidiDelayStep: store `0.1f + std::clamp(gateScaleNorm, 0.0f, 1.0f) * 1.9f`. Run the generator again and commit the five files in plugins/gradus/resources/presets/Arp v1.7.; parameters: Factory MIDI-delay presets store a normalized gate scale in the plain field: echo gates are 26-47 %. midiDelayGateScaleSteps holds the plain multiplier 0.1-2.0, but the five setMidiDelayStep calls and the ArpState constructor in tools/gradus_preset_format.h write (x-0.1)/1.9, the normalized value, and copyDefinition does no conversion. Fix proposed there: In tools/gradus_preset_generator.cpp pass plain multipliers (1.0f, 0.8f, 1.0f, 0.9f, 0.6f) at the five setMidiDelayStep calls and clamp to 0.1f..2.0f inside setMidiDelayStep; in tools/gradus_preset_format.h initialise midiDelayGateScaleSteps to 1.0f and fix the comment; regenerate the presets.

**Verification.** Round 1, confirmed: tools/gradus_preset_generator.cpp:451 stores the normalized argument, and copyDefinition (3119) copies it unconverted into midiDelayGateScaleSteps, which holds the plain multiplier: only the parameter path converts with 0.1 + v * 1.9 (arpeggiator_params.h:533), while the state is written raw (1630) and loaded raw with a clamp to 0.1..2.0 (2005). The shipped files carry the error: the gate-scale block at byte 2832 holds 0.4737 (Dotted Echo, Scatter Delay), 0.4211 (Fading Canon), 0.3684 (Fifth Cascade) and 0.2632 (Octave Rain), although the generator's own comment says '1.0x gate' (2848). MidiNoteDelay multiplies 0.8 x delay by that factor again for each repeat (midi_note_delay.h:295-335), so at 120 BPM Dotted Echo gives 142 / 67 / 32 ms instead of 300 ms each; the probe's csv (audit_audibility-followupthree.csv) shows the same numbers. Correction to the size: only the last echoes reach 1 to 31 ms, and the probe compares all five with 1.0x although three presets intend 0.9, 0.8 and 0.6, so part of their shrinking is meant (Octave Rain should give 60 / 36 / 22 ms, not 100 ms). Onsets, pitches and velocities are right, but every echo of all five presets that show the Delay lane has the wrong length, and no ruling or changelog entry covers it.

#### GRA-022 — Releasing the keys inside a ratcheted step: the released note's remaining ratchet hits play when the next key is pressed

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** sequencer | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.cpp:144-172`

**Problem.** When the last key is released, the idle branch runs emitPanicNoteOffs() and returns, but ratchetSubStepsRemaining_, ratchetSubStepCounter_ and the stored ratchetNotes_ stay. While idle the sub-step counter does not move. With a running transport and tempo sync the next key does not restart the clock (`if (!hostSynced) restartStepClock();`) but waits for the grid, and in that wait the main loop fires the old sub-steps.

**Consequence.** Wrong notes: with a ratchet lane and the host playing, a new key is preceded by one to three hits of the previous, long released note.

**Evidence.** Measured with the real Processor, Live, 1/4, ratchet 4, playing: key 60 released at beat 1.3, key 72 pressed at beat 4.3: NoteOns 60@4.5000 60@4.7500 72@5.0000. The emitPanicNoteOffs() body (arpeggiator_core.h:1709) clears currentArpNoteCount_, pendingNoteOffCount_ and the flags, not the ratchet counters; the transport-stop and loop branches do clear them.

**Suggested fix.** dsp/include/krate/dsp/processors/arpeggiator_core.h, emitPanicNoteOffs(): at the end also set ratchetSubStepsRemaining_ = 0, ratchetSubStepCounter_ = 0 and ratchetSubStepIndex_ = 0. All callers (panic, disabled, empty held buffer) end the running step's notes. On a source switch it also stops the old source's remaining ratchet hits. Shared with Ruinae: run ruinae_tests.

**Failing test.** TEST_CASE "ArpeggiatorCore: a key pressed after an idle gap does not play the released key's ratchet sub-steps" in dsp/tests/unit/processors/arpeggiator_core_step_clock_test.cpp. Tempo sync, 1/4 at 120 BPM, 48 kHz, ratchet lane step 0 = 4, syncToMusicalPosition before every block; noteOn 60 at 0, noteOff 60 at beat 1.3, noteOn 72 at beat 4.3, run to beat 6. Assert that no NoteOn with note 60 has a position after beat 1.3 and that the first NoteOn after beat 4.3 is 72 at beat 5. Today 60 sounds at 4.5 and 4.75.

**Also reported as.** lanes: Releasing the keys in the middle of a ratchet leaves its remaining hits armed: the next key press plays the OLD note. When the held buffer is empty, processBlock emits the NoteOffs, sets idle_ and returns, but ratchetSubStepsRemaining_ and ratchetSubStepCounter_ stay as they are. When a new key comes and the clock follows the host (tempo sync, host playing), the step waits for its grid point, so the walk runs the frozen sub-steps first and fireSubStep plays ratchetNote_ of the old chord. Without host sync the restart fires a step at once, which overwrites the ratchet state, so only the synced case shows it. Fix proposed there: ArpeggiatorCore::emitPanicNoteOffs (arpeggiator_core.h:1709): also set ratchetSubStepsRemaining_ = 0, ratchetSubStepCounter_ = 0 and ratchetSubStepIndex_ = 0. In processBlockImpl, in the 'heldNotes_.empty() && sourceMode_ != Sequencer' branch, clear the same three before 'idle_ = true', so the state is also gone when needsDisableNoteOff_ was not set. The fix reaches Ruinae.

**Verification.** Round 1, confirmed: When the last key goes up, processBlockImpl takes the empty-buffer branch (arpeggiator_core.cpp:144-157), and emitPanicNoteOffs (arpeggiator_core.h:1709) clears the sounding notes and pending releases but not ratchetSubStepsRemaining_, while the disable (h:428), transport-stop (cpp:84) and loop (cpp:104) paths do clear it. With tempo sync and a valid host position (plugins/gradus/src/processor/processor.cpp:420-421) the next key skips restartStepClock (cpp:165-169) and waits for the grid, so the main loop counts the frozen sub-steps down (cpp:214-218, 295) and fireSubStep plays the stored ratchetNote_ of the released key. I reproduced it with a small program against the real core (1/4, ratchet 4, 120 BPM, 48 kHz): release at beat 1.3, new key at 4.3 gives 60@4.50, 60@4.75, 72@5.00; release at 1.1 gives three old notes, at 1.6 one, at 1.9 none. Limits: it needs Latch Off, a ratcheted step released before its last sub-step and a new key far enough ahead of the next grid point; Retrigger Note (resetLanes in noteOn, h:373) and an unsynced clock do not show it, but Retrigger Off, the default, and Beat do. I found no ruling or changelog entry that intends or covers it, and the result is audible wrong notes in normal playing with the host running.

### Medium

#### GRA-003 — The 256-slot echo pool drops the next echoes first: a 4-note chord at 1/16 with 8 repeats keeps 1 of 8

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** echoes | **At:** `dsp/include/krate/dsp/processors/midi_note_delay.h:276-337, 513-570`

**Problem.** scheduleEchoes puts all repeats of a note (up to 16) into the pool at once, so the pool fills with echoes that are seconds away. When it is full, addPendingEcho steals slot 0, the oldest entry, which is the echo that is due next or is sounding now. The far repeats that replaced it are stolen in turn before their time comes.

**Consequence.** Once the pool is full, the number of repeats collapses to a few, with no sign to the user. A chord pattern with long repeats loses nearly its whole echo tail, and echoes that sound at that moment are cut short. The first notes after a pause still have all their repeats, so the pattern changes after a few steps.

**Evidence.** Probe on the real Processor, 120 BPM, arp 1/16, delay 1/4, decay 10 to 20 %, NoteOns counted from 12 s to 16 s. Mode Chord with 4 keys and 8 repeats: 128 echoes of 1024 (1.0 per note). 3 keys, 8 repeats: 192 of 768 (2.0 per note). 3 keys, 6 repeats: 320 of 576. 2 keys, 8 repeats: 256 of 512. One key, 16 repeats: 96 of 512 (3.0 per note); one key, 16 repeats, 1/8 delay: 320 of 512. 3 keys with 5 repeats and 4 keys with 4 repeats are complete. Code: `// Steal oldest (first slot).` `const auto& evicted = pendingEchoes_[0];` and `static constexpr size_t kMaxPendingEchoes = 256;`.

**Suggested fix.** midi_note_delay.h: keep one waiting entry per source note, not one per repeat. Give PendingEcho the fields of its chain: sourceNote, repeat index k, feedbackCount, velocityRetain, pitchShift, gateScale, the accumulated velocity (float, unrounded) and accumulated gate factor, the exact delay in samples (double) and the time of the source note (int64, decremented by blockSize in advanceAndCompact like the other two). scheduleEchoes adds only repeat 1. emitDueNoteOns, when it takes repeat k (whether it sounds or is dropped for an overlap), adds repeat k+1 if k < feedbackCount and its rounded velocity is >= 1, at chain origin + llround((k+1) * exactDelay), so the times stay sample-exact as today (MidiNoteDelay_EchoesAtRoundedExactTime). Raise kMaxPendingEchoes to 1024: 4 notes x 64 steps of chain life is 256 waiting entries plus the sounding ones. When the pool is still full, steal the waiting entry with the lowest next velocity, oldest first on a tie, and never a sounding echo while a waiting one exists; keep the existing emergency queue for the case where all are sounding. The pool is a fixed std::array member, so nothing is allocated. Adapt the tests that read pendingCount() right after scheduling and the two stealing tests (GMF-003, MidiNoteDelay_PoolStealingIsBlockInvariant) to the new occupancy without weakening their NoteOff and block-invariance assertions.

**Failing test.** TEST_CASE("MidiNoteDelay: a 4-note chord at 1/16 keeps all 8 repeats", "[MidiNoteDelay][overflow]") in dsp/tests/unit/processors/midi_note_delay_test.cpp. 120 BPM, 44.1 kHz, block 512, 512 output slots; the step config is active, Synced, noteValueIndex 13 (1/4), feedbackCount 8, velocityDecay 0.1, gateScaling 0.1. So that no pitch is struck while it is held, step n plays chord floor(n / 4) mod 9 of nine chords without a common pitch (36 pitches). Feed four NoteOns every 5512.5 samples (rounded) for 16 s with NoteOffs 2000 samples later. Assert: in the window 8 s to 12 s the number of echo NoteOns is 8 times the number of source NoteOns (today it is 1 time), and over the whole run each NoteOn has one NoteOff.

**Also reported as.** measured: The 256 echo slots run out in normal use and the next echoes are the ones thrown away. scheduleEchoes puts every repeat of a note into a pool of 256 slots at once. When the pool is full the first slot is stolen, and that is the oldest entry, so the echo that is due next is lost. Fix proposed there: midi_note_delay.h: keep one waiting entry per source note, not one per repeat. Give PendingEcho the chain's fields (source note, repeat index k, feedbackCount, velocityRetain, pitchShift, gateScale, the two accumulators, the exact delay in samples as double, the origin time). scheduleEchoes adds only repeat 1; emitDueNoteOns, when it takes repeat k, adds repeat k + 1 if k < feedbackCount and its rounded velocity is >= 1, at origin + llround((k + 1) * exactDelay), so the times stay as today. Raise kMaxPendingEchoes to 1024 (a fixed member array, no allocation). When it is still full, steal the waiting entry with the lowest velocity, never a sounding one while a waiting one exists. Adapt the tests that read pendingCount() right after scheduling without weakening their NoteOff and block-size assertions.

**Verification.** Round 1, confirmed: scheduleEchoes adds every repeat of a note at once (dsp/include/krate/dsp/processors/midi_note_delay.h, loop over feedbackCount), and addPendingEcho at 256 entries evicts pendingEchoes_[0], the oldest entry, so nearer echoes go first; Processor::render routes all arp output through it (plugins/gradus/src/processor/processor.cpp:548) with no other guard. My own drive of MidiNoteDelay (120 BPM, 1/16 steps, 1/4 delay, decay 10 %, 12 to 16 s) gave exactly the reported numbers: 4 notes x 8 repeats 1.00 per note, 3 x 8 2.00, 3 x 6 3.33, 1 x 16 3.00, while 3 x 5 and 4 x 4 are complete; the saved probe audit_accuracy-E2-echo-slots.csv shows the same mechanism (4-note chord, 16 repeats of 500 ms: 256 of 2048 play). CHANGELOG.md:196 and :292 describe the 256 slots and oldest-stealing, but only as an overflow policy for note-offs, not as a ruling that repeats may collapse. Medium, not high: every NoteOn kept its NoteOff, the default of 3 repeats is complete even with 4-note chords, and the loss needs roughly 6 or more repeats on chords or more than 10 on a single line, with a long delay and slow decay; the five factory delay presets use 2 to 6 repeats, mostly on single lines at 1/8.

#### GRA-004 — Gate Scale above 100 % multiplies per repeat without a limit: late echoes hold for minutes

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** echoes | **At:** `dsp/include/krate/dsp/processors/midi_note_delay.h:295-337`

**Problem.** The echo gate is 0.8 x delay x gateScale^k, with k up to 16 and gateScale up to 2, and nothing limits the product. At 200 % repeat 8 is 205 delay times long and repeat 16 is 52429 delay times long.

**Consequence.** The last repeats sound as stuck notes long after the keys are up, pile up as a drone in the instrument behind Gradus and keep their pool slots, which makes later echoes drop. Gradus has no panic control and Live mode never flushes the echoes, so only deactivating the plug-in ends them.

**Evidence.** Probe on the real Processor, 120 BPM, one short key press, delay 1/8 (250 ms), decay 10 %. 200 % and 16 repeats: last echo NoteOn at 4.0 s, 4 notes still on after 1200 s. 200 % and 8 repeats: last NoteOff at 53.2 s. 150 % and 16 repeats: last NoteOff at 135.4 s. 125 % and 16 repeats: 11.1 s. At 100 %: 4.2 s. getTailSamples reports 13111 s for 200 % and 16 repeats. Code: `baseGateExact * static_cast<double>(gateScaleAccum)` and `gateScaleAccum *= gateScale;` with no clamp on the accumulator.

**Suggested fix.** midi_note_delay.h, scheduleEchoes: clamp the accumulator after each multiplication, `gateScaleAccum = std::min(gateScaleAccum * gateScale, kMaxGateScaling);`. Every echo is then at most 1.6 delay times long; repeat 1 and every setting at or below 100 % stay as they are. plugins/gradus/src/processor/processor.cpp, getTailSamples (the loop `gn *= g`, lines 209-212): apply the same limit, `gn = std::min(gn * g, static_cast<double>(MidiNoteDelay::kMaxGateScaling));`, and correct the formula in the comment above it. tail_samples_test.cpp: update the expected value of any case with a gate scale above 1. The test GMF-003 in midi_note_delay_test.cpp relies on the unlimited growth to hold its echoes open (10 ms delay, scale 2): give it a 2000 ms delay and blocks long enough that more than 16 echoes sound, and keep its assertions.

**Failing test.** TEST_CASE("MidiNoteDelay: echo gate stops growing at the gate scale limit", "[MidiNoteDelay][gate]") in dsp/tests/unit/processors/midi_note_delay_test.cpp. One NoteOn 60 v127 at 120 BPM, Synced 1/8 (11025 samples), feedbackCount 16, velocityDecay 0, gateScaling 2, pitchShiftPerRepeat 1 so that every echo has its own pitch. Run 30 s of blocks. Assert: 16 echo NoteOns, each with a NoteOff at most 1.6 x 11025 samples (+1) after it, repeat 1 exactly 17640 samples long, pendingCount() == 0 at the end.

**Verification.** Round 1, confirmed: scheduleEchoes (dsp/include/krate/dsp/processors/midi_note_delay.h:295-337) clamps only the per-repeat factor to 0.1..2 and multiplies gateScaleAccum without a limit, and processor.cpp:909-928 passes the step values through unguarded; the law 0.8 x d x g^k reproduces every quoted number (1/8 at 120 BPM: 53.2 s at 200 % and 8 repeats, 135.4 s at 150 % and 16, 13111 s at 200 % and 16), and probe E3 reads the same growth (100 ms: 5242.9 s). In Live nothing ends such a note early except a pool steal: flushWithNoteOffs is called only on deactivation (processor.cpp:134) and on a Sequencer transport start (processor.cpp:361), and Gradus handles no All Notes Off. Medium, not high: the compounding itself is documented (MANUAL.md:286, 'gate *= gate scaling'), so the defect is the missing bound, and it needs a gate scale well above 100 % together with many repeats and a low velocity decay. At the default 3 repeats 200 % gives at most 6.4 delay times, the default 50 % decay ends the chain at repeat 7 (arpeggiator_params.h:343-353, midi_note_delay.h:310), and no delay preset in gradus_preset_generator.cpp goes above 1.0x. One consequence is misstated: a full pool steals its oldest echo and sends its NoteOff (midi_note_delay.h:521-552), so later echoes are normally not dropped; the long ones are cut instead.

#### GRA-005 — Speed Curve bar covers the first cells of the Pitch pin-flag strip

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** editor-wiring | **At:** `plugins/gradus/src/controller/controller_verify_view.cpp:872-879`

**Problem.** The speed-curve control container is placed at strip.top + 56, height 14, which is exactly the pin-flag row (DetailStrip header 56, pin row 14). It is opaque and is added to the frame after the DetailStrip, so it lies over the PinFlagStrip (a child of the strip from x=40). It is visible on the Pitch tab and is 74 px wide collapsed, 208 px with the curve enabled.

**Consequence.** On the Pitch tab the first pin cells are hidden and cannot be clicked: with 16 steps (23.5 px per cell) step 1 and part of step 2 when collapsed, steps 1 to 7 when the speed curve is on. Those steps cannot be pinned or unpinned in the editor.

**Evidence.** constexpr float kContainerY = 56.0f;  // pin row y within strip ... container->setBackgroundColor(VSTGUI::CColor(26, 26, 46, 255)); ... frame->addView(container); detail_strip.h: kTabBarHeight 24 + kPerLaneRowHeight 32, kPinRowHeight 14; pinRect(pinLeft=40, pinTop=56, stripWidth, 70); refreshSpeedCurveBar: r.right = r.left + (curveEnabled ? 208.0f : 74.0f)

**Suggested fix.** controller_verify_view.cpp, constructArpLanes (and the overlayRect comment): move the speed-curve container out of the pin row, for example into the free part of the DetailStrip per-lane row (strip.top + 24..56) where it does not overlap the swing/jitter and lane contextual knobs of editor.uidesc, or into a row of its own. Keep: the toggle, depth knob and preset menu act on the lane the window shows, the bar is hidden on the Delay tab, the depth knob stays bound by tag, and the pin strip columns stay aligned with the pitch bars (left inset 40).

**Failing test.** TEST_CASE "Gradus: pin strip cells are not covered by the speed curve bar", plugins/gradus/tests/unit (editor test): open the editor, select the Pitch lane, with the curve off and on; for every pin cell centre assert that frame->getViewAt(point, deep) returns the PinFlagStrip.

**Verification.** Round 1, confirmed: The speed-curve container is built at strip.top+56, height 14, opaque, and added to the frame (controller_verify_view.cpp:868-882) in the opened hook, i.e. after the uidesc template (controller.cpp:361-364). The PinFlagStrip lies inside the DetailStrip at the same y, from x=40 to 416 (controller_verify_view.cpp:605-647, detail_strip.h:120-125), and nothing hides or moves the bar on the Pitch tab: refreshSpeedCurveBar shows it for lanes 0-7, 74 px wide, 208 px with the curve enabled (controller.cpp:437-476). It therefore covers 34 px or 168 px of the 376 px pin row; VSTGUI walks children topmost first and stops at a non-transparent view (cviewcontainer.cpp, onMouseDownEvent), so clicks there never reach the pins. At 16 steps (23.5 px each) step 1 and part of step 2 are covered, or steps 1-7 with the curve on; step 1 is wholly covered from 12 steps up, while short lanes keep a clickable part of it. The site image lane-pitch.png shows a free pin row only because the screenshot helper draws the template root and leaves out frame overlays (editor_screenshot.h:17-18). Medium, not high: the remaining cells work, the pin flags stay reachable through host automation or by shortening the lane first, and no note is played wrong.

#### GRA-012 — The Euclidean dot ring shows a different rhythm from the one that plays: its Bjorklund code loses groups

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** lit-rhythm | **At:** `plugins/gradus/src/ui/euclidean_center.h:116-157`

**Problem.** The ring has its own generator instead of the engine's EuclideanPattern. After joining `count` groups it first erases everything behind them (groups.begin() + divisor + count to end) and only then the joined ones, so the leftover groups of the Euclidean division are thrown away. The published algorithm keeps them. The returned list is then shorter than `steps`, and draw() reads pattern[i] for i < steps_, past the end of the vector<bool>. Where the code does work (for example E(5,8)) it starts on another rotation than the engine's accumulator. A third difference: the engine takes Rotation modulo Steps, while the ring ignores a Rotation that is equal to or above Steps.

**Consequence.** With Euclidean on, the player sees dots and a polygon that are not the rhythm being heard, for nearly every setting, and the last dots are arbitrary memory bits that can change from one redraw to the next. The tresillo E(3,8) and the 13 Euclidean factory presets' hit and step counts are all drawn wrong.

**Evidence.** The function compiled unchanged against EuclideanPattern::generate at rotation 0: 457 of the 496 patterns with 2 <= n <= 32, 1 <= k < n differ from the engine; only 93 are even the same rhythm up to rotation. E(3,8) returns 6 entries x.x.x. while the engine plays x..x..x. ; E(5,16) returns 10 entries x.x.x.x.x. while the engine plays x...x..x..x..x.. ; E(5,8) returns x.xx.xx. while the engine plays x.x.xx.x. Code: `groups.erase(groups.begin() + divisor + count, groups.end()); groups.erase(groups.begin() + divisor, groups.begin() + divisor + count);` and `if (rotation_ > 0 && rotation_ < steps_)`.

**Suggested fix.** plugins/gradus/src/ui/euclidean_center.h: include <krate/dsp/core/euclidean_pattern.h>, delete generateEuclidean and the rotation block in draw(), and add a public `static std::uint32_t patternFor(int hits, int steps, int rotation)` that returns Krate::DSP::EuclideanPattern::generate(std::clamp(hits, 0, steps), steps, rotation), the same call as ArpeggiatorCore::regenerateEuclideanPattern. In draw(), replace `pattern[i]` (dots and polygon) by Krate::DSP::EuclideanPattern::isHit(mask, i, steps_). Regenerate the manual and site screenshots that show the ring with Euclidean on.

**Failing test.** TEST_CASE("Euclidean ring draws the rhythm the engine plays", "[ui][euclidean]") in a new plugins/gradus/tests/unit/ui/euclidean_center_test.cpp (add it to plugins/gradus/tests/CMakeLists.txt): assert that EuclideanCenter::patternFor(3, 8, 0) has hits exactly at 0, 3 and 6; that for all steps 2..32, hits 0..32 and rotations 0..31 the mask equals the hits of an ArpeggiatorCore set to the same three values (EuclideanPattern::generate with clamped hits) and has min(hits, steps) set bits; and that patternFor(3, 8, 10) equals patternFor(3, 8, 2). To see it red first, let patternFor wrap the present generateEuclidean plus the present rotation rule.

**Sources.** Demaine, Gomez-Martin, Meijer, Rappaport, Taslakian, Toussaint, Winograd, Wood, The Distance Geometry of Music, 2007 (arXiv 0705.4085), sections 2.2 to 2.4 (Bjorklund's algorithm and the list of Euclidean rhythms, E(3,8) = [x..x..x.]); Morrill, On the Euclidean Algorithm: Rhythm Without Recursion, 2022 (arXiv 2206.12421), section 1

**Verification.** Round 1, confirmed: plugins/gradus/src/ui/ring_renderer.h:479-491 draws the ring through EuclideanCenter::draw with the raw hits / steps / rotation parameters, and generateEuclidean (euclidean_center.h:116-157) erases every group behind divisor + count before it erases the joined ones, so the leftover groups are lost; the engine plays EuclideanPattern::generate (arpeggiator_core.h:1833-1836, arpeggiator_core.cpp:736). I compiled the function unchanged against the engine's generator at rotation 0: 457 of 496 patterns differ, 403 return fewer than n entries, 93 are the same rhythm up to rotation; E(3,8) gives x.x.x. (6 entries) against x..x..x. and even E(4,16) gives 8 entries. draw() then indexes pattern[i] up to steps_ - 1, past size(), which is undefined behaviour; since the result reserves `steps` bits the read stays inside the allocated words, so a release build shows unspecified dots rather than crashing. No guard, test or documented decision covers it, and CHANGELOG.md:333 promises that the ring shows the current rhythm. The note stream is right and only the editor's picture is wrong, hence medium instead of high.

#### GRA-016 — Lowering Octave Range while the arp runs leaves it in an octave that no longer exists; with one key in Up/Down it stays there for ever

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** modes | **At:** `dsp/include/krate/dsp/primitives/held_note_buffer.h:240-242`

**Problem.** setOctaveRange changes octaveRange_ but not octaveOffset_, which can then be >= octaveRange_. (1) Sequential order: octaveOffset_ is corrected only when the pattern wraps, so the rest of the pass plays outside the range. (2) advanceDown computes (octaveRange_ - 1) - octaveOffset_, which becomes negative: the notes go up to three octaves BELOW the held ones, and below 0 the cast to uint8_t wraps to 244-255, which the pitch stage clamps to 127. (3) UpDown and DownUp with one held note step the octave only `if (octaveRange_ > 1)`, so at range 1 the stale offset is never corrected.

**Consequence.** Turning Octave Range down during play gives wrong notes: too high in Up, Converge, Diverge and As Played, too low in Down, and note 127 in Down with low keys. In Up/Down and Down/Up with one key the arp stays one to three octaves too high until the mode changes, a retrigger or a transport loop, even over new single keys.

**Evidence.** `octaveRange_ = std::clamp(octaves, 1, 4);` is the whole setter; applyOctave: `static_cast<uint8_t>(std::min(127, baseNote + octaveOffset * 12))` has no lower limit. Measured, range 4 to 1 at the third octave, keys 36 40 43 47: Up continues 72 76 79 83 36 40; Down continues 11 7 4 0 47 43. Keys 24 28 31, Down: 251 248 244 31 28 24. Range 3 to 1, one key 60, UpDown and DownUp: 84 on all of the next 5000 steps.

**Suggested fix.** held_note_buffer.h, NoteSelector::setOctaveRange: after the clamp add `if (octaveOffset_ >= octaveRange_) octaveOffset_ = 0;` (the position in the pattern stays). In applyOctave clamp to both limits: `std::clamp(static_cast<int>(baseNote) + octaveOffset * 12, 0, 127)`. Ruinae uses the same selector and modulates the octave range, so it gets the same correction.

**Failing test.** TEST_CASE("NoteSelector - lowering the octave range takes effect on the next note", "[note_selector_octave]") in dsp/tests/unit/primitives/held_note_buffer_test.cpp: for modes Up, Down, UpDown, DownUp, Converge, Diverge, AsPlayed and both octave modes: hold 36 40 43 47, range 4, advance until the octave offset is 2 or 3 (Sequential: 9 steps, 13 for UpDown and DownUp; Interleaved: 2 steps), then setOctaveRange(1). Assert that each of the next 12 notes is one of the four held pitches. Section 2: one key 60, range 3, UpDown and DownUp, 2 steps, range 1: the next 20 notes are all 60.

**Verification.** Round 1, confirmed: held_note_buffer.h:240-242 only clamps octaveRange_, and the live path (plugins/gradus/src/processor/processor.cpp:967-971 -> arpeggiator_core.h:448-449) adds no selector reset, so octaveOffset_ stays stale until the pattern wraps (357-361). I compiled the unchanged header: range 4 to 1 at the third octave with keys 36 40 43 47 gives 60 64 67 71 in Up and 23 19 16 12 in Down before the held notes return; Down with keys 24 28 31 at the fourth octave gives 251 248 244, which the pitch stage clamps to 127 (arpeggiator_core.cpp:992-996). With one key in UpDown or DownUp the `if (octaveRange_ > 1)` at held_note_buffer.h:426 and 461 never corrects the offset: 84 on 5000 of 5000 steps for key 60, and a new single key 65 plays 89, because releasing all keys does not reset the selector (arpeggiator_core.cpp:146-158). No guard, test or ruling covers it; only a mode change, a retrigger, a transport loop or restart, or holding more than one key clears it. Medium instead of high: with several keys the error lasts at most the rest of one pass (one note group in Interleaved), and the permanent case needs one key, one of two modes, and a change to exactly range 1 while the offset is above 0.

#### GRA-017 — Factory speed curves are all flat: five presets built on speed curves have no curve

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** parameters | **At:** `tools/gradus_preset_generator.cpp:405-427`

**Problem.** setSpeedCurve stores only enabled, presetIndex and depth; the points stay the constructor default (two points at y=0.5). The processor bakes the table from points only, never from presetIndex.

**Consequence.** Breathing Pulse, Accelerando Rush, Polymetric Drift, Meditative Loops and Octave Rain get no timing modulation, although the curve is shown as enabled with a Sine / Triangle / Saw preset.

**Evidence.** Decoded .vstpreset files: every enabled curve has all y and control-point y = 0.5 (e.g. Accelerando_Rush L0 presetIndex=4, y=0.5). Generator comment: "the preset index tells the plugin to apply the built-in shape"; SpeedCurveData::bakeToTable reads only points.

**Suggested fix.** In setSpeedCurve (tools/gradus_preset_generator.cpp) fill curve.points with the same points SpeedCurveEditor::applyPreset produces (generatePreset in plugins/gradus/src/ui/speed_curve_editor.h or speed_curve_data.h; convert to the generator SpeedCurvePoint), then regenerate plugins/gradus/resources/presets with the generator target.

**Failing test.** TEST_CASE "Gradus factory presets: every enabled speed curve is not flat" in plugins/gradus/tests/unit/parameters/factory_preset_data_test.cpp: load each .vstpreset component state with readComponentState; for each lane with speedCurves[i].enabled, bakeToTable and assert max - min > 0.1.

**Also reported as.** measured: The speed curves of five factory presets are flat lines. setSpeedCurve stores the preset index and the depth but leaves the curve's points at the two default flat ones. Processor::setState bakes only the points; the index does nothing. Fix proposed there: gradus_preset_generator.cpp, setSpeedCurve: fill curve.points from the same preset shapes as the editor (plugins/gradus/src/ui/speed_curve_presets.h) for presetIdx; generate the five presets again.

**Verification.** Round 1, confirmed: setSpeedCurve (tools/gradus_preset_generator.cpp:405-427) writes only enabled, presetIndex and depth, and the generator copies the two default points unchanged (3092-3110); I decoded the five shipped .vstpreset files and all nine enabled curves have two points with every y and handle y at 0.5. Processor::setState bakes the points only (processor.cpp:683-697, speed_curve_data.h:94), nothing in the processor turns presetIndex into a shape, and a table value of 0.5 gives offset 0 in arpeggiator_core.cpp:610-629. The probe agrees: four of the five presets give the same note list with the curves off, and a step-shaped curve sent by message changes all of them; Polymetric_Drift does differ with the curves off, so 'no effect' is not exact there. The consequence is overstated: a speed curve changes how fast a lane is read, not when notes start, so what is missing is the velocity order (Breathing Pulse, Accelerando Rush, Meditative Loops, Octave Rain) and the velocity, gate and pitch order (Polymetric Drift). The feature works when the user picks a shape in the editor and no note is wrong or stuck, so this is a content defect in five presets: medium, not high.

#### GRA-018 — Jazz Improv and Meditative Loops select a Markov preset but play the uniform matrix

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** parameters | **At:** `tools/gradus_preset_generator.cpp:2775-2802`

**Problem.** The generator sets markovPreset = 1 / 2 without writing markovMatrix. The engine uses only the 49 cells, and a preset load never derives cells from markovPreset (only the editor pick does).

**Consequence.** Both presets choose every next note with equal probability while the menu reads Jazz / Minimal.

**Evidence.** Decoded states: Jazz_Improv markovPreset=1 and Meditative_Loops markovPreset=2, all 49 cells 1/7. applyParamsToEngine copies arpParams_.markovMatrix into setMarkovMatrix.

**Suggested fix.** In tools/gradus_preset_generator.cpp include <krate/dsp/processors/markov_matrices.h> and add a setMarkovPreset helper that sets markovPreset and copies getMarkovPresetMatrix(preset) into s.arp.markovMatrix; use it in both presets and regenerate.

**Failing test.** TEST_CASE "Gradus factory presets: Markov preset matches its cells" in plugins/gradus/tests/unit/parameters/factory_preset_data_test.cpp: for each preset with markovPreset in 0..4, assert markovMatrix equals getMarkovPresetMatrix(markovPreset) cell by cell.

**Verification.** Round 1, confirmed: The generator sets only markovPreset = 1 / 2 (tools/gradus_preset_generator.cpp:2775, 2802), the definition's 49 cells default to 1/7 (tools/gradus_preset_format.h:209) and are copied as they are (line 3082); decoding the two shipped .vstpreset files gives preset int 1 and 2, each followed by 49 cells of 1/7. The loader reads both fields without deriving cells (arpeggiator_params.h:1916-1925), the processor passes only the cells to the engine (processor.cpp:1077-1085), and only a pick in the Markov editor writes the matrix (controller_view_sync.cpp:157-178). That load rule is a user ruling (CHANGELOG.md:67), so the defect is in the preset data, not in the load path. Two details of the consequence are wrong: the editor's menu shows Custom, not Jazz / Minimal, because shownPresetIndex compares the cells (markov_matrix_editor_logic.h:130-141, controller_view_sync.cpp:329), and the draw is uniform over the 7 degrees, not over the held notes, since a degree that is not held maps to the nearest held one (held_note_buffer.h:730-750). The advertised ii-V-I bias (V to I 0.55 instead of 0.14) and self-loops (0.50 to 0.62 instead of 0.14) are lost, but only in these two presets, and every note is still a held note with correct timing, so medium rather than high.

#### GRA-019 — Source Sequencer: re-activating the plugin while the transport runs leaves the sounding note stuck (F4 / GMF-001 incomplete)

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** sequencer | **At:** `plugins/gradus/src/processor/processor.cpp:359-362`

**Problem.** setActive(false) records a panic note-off for the sounding arp notes and setActive(true) keeps it (resetRetainingPanicNoteOff), but setActive(true) also sets wasTransportPlaying_ = false. The first process() with the transport still playing is therefore a play edge in Sequencer mode, and actOnHostCallFacts() calls arpCore_.reset() before the arp renders. reset() clears panicRequested_ and currentArpNoteCount_, so the owed NoteOff is never sent. Live mode is not affected, and the existing F4 / GMF-001 tests cover Live only.

**Consequence.** Any host re-activation during playback (buffer size or sample rate change, plug-in reconfiguration) leaves a note hanging in the instrument behind Gradus, even after the transport stops.

**Evidence.** processor.cpp:359-360 `if (isSequencer && isPlaying && !wasTransportPlaying_) { arpCore_.reset();`. Measured with the real Processor (48 kHz, 120 BPM, 1/8, 8-step pattern): play 1.1 beats, setActive(false), setActive(true), one playing block, then stopped for 2 beats: pitch 62 has 1 NoteOn without a NoteOff. Same with setupProcessing in between. The same script in Live mode: 0 outstanding.

**Suggested fix.** plugins/gradus/src/processor/processor.cpp, Processor::actOnHostCallFacts: in the play-edge branch replace `arpCore_.reset();` by `arpCore_.notifyTransportLoop();` and keep midiDelay_.flushWithNoteOffs(). processBlockImpl then discharges the panic first, and its transportLoopPending_ branch sends the remaining NoteOffs and restarts selector, swing, lanes and step clock at step 0, so the pattern still restarts. Correct the comment above it. Tried on a copy of processor.cpp: 0 outstanding, the pattern still restarts at step 0. This one change also fixes the lost transpose key (separate finding).

**Failing test.** TEST_CASE "Sequencer: re-activation while the transport plays does not strand the sounding note" in plugins/gradus/tests/unit/processor/set_active_flush_test.cpp. Harness with Source = Sequencer (kArpSourceModeId 1.0), 8 non-rest steps, context with kProjectTimeMusicValid and an advancing ppq. Run until outstanding() == 1, call setActive(false), setActive(true) (second section: reconfigure() in between), run 1 block with kPlaying set, clear kPlaying, run 2 s. Assert outstanding() == 0. Today it is 1.

**Also reported as.** process: GMF-001 incomplete: in Sequencer mode the play-edge reset wipes the panic NoteOffs, so a note hangs after a reactivation with the transport running. setActive(false) records a panic and setActive(true) keeps it with resetRetainingPanicNoteOff(), but it also sets wasTransportPlaying_ = false. If the transport plays in the first process() call, actOnHostCallFacts() sees a rising edge and calls arpCore_.reset(), which clears panicRequested_ and currentArpNotes_ before arpCore_.processBlock() can send the NoteOffs. The same happens when Source changes from Live to Sequencer in the block in which the transport starts: onParamsDelivered() requests the panic, then the play-edge reset() deletes it. Fix proposed there: Do not call reset() on the play edge. Add `void requestTransportRestart() noexcept { wasPlaying_ = false; }` to ArpeggiatorCore: the next processBlock() then sends any requested panic first and its own restart branch (`if (!wasPlaying_)`) resets the selector, the swing and all lanes and restarts the clock, and syncToMusicalPosition() re-anchors because wasPlaying_ is false. In Processor::actOnHostCallFacts replace `arpCore_.reset();` with `arpCore_.requestTransportRestart();` and keep midiDelay_.flushWithNoteOffs(). This also keeps heldNotes_ (see the finding on the transposition key). Check that sequencer_transport_gating_test.cpp and the block-rate cases stay green.

**Verification.** Round 1, confirmed: setActive(false) records the panic (plugins/gradus/src/processor/processor.cpp:133) and setActive(true) keeps it with the tracked notes (116; dsp/include/krate/dsp/processors/arpeggiator_core.h:295-310) but sets wasTransportPlaying_ = false (122), so in Sequencer mode a first call with kPlaying is a rising edge and processor.cpp:359-360 calls arpCore_.reset(), which zeroes currentArpNoteCount_, pendingNoteOffCount_ and panicRequested_ (arpeggiator_core.h:325-330). render() runs actOnHostCallFacts() (processor.cpp:413) before ArpeggiatorCore::processBlock could discharge the panic (arpeggiator_core.cpp:56-58), so the owed NoteOffs are never sent; midiDelay_.flushWithNoteOffs() covers echoes only, and the comment above the branch argues from a stopped, silent sequencer, which does not hold here. The result contradicts the 'notes left sounding' entry of plugins/gradus/CHANGELOG.md:219, so it is not intended. This is a source trace: I did not run the finding's script, and found no probe output for it in specs/gradus-audit/probes/. Severity is medium, not high: it needs Source = Sequencer, a note sounding at the deactivation and a host that re-activates with the transport already running, and the restarted pattern normally strikes and releases the same programmed pitch again within one loop, which ends the hang on most synths; it stays when playback stops first or the pitch does not recur, for example a transposed one, because the re-activation also clears the held transpose key.

#### GRA-020 — Source Sequencer: a transpose key held before Play is forgotten when the transport starts

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** sequencer | **At:** `plugins/gradus/src/processor/processor.cpp:359-362`

**Problem.** The play edge calls arpCore_.reset(), and reset() runs heldNotes_.clear() and physicalKeysHeld_ = 0. The keys that are physically down are the transposition root and base velocity in Sequencer mode (spec 142 FR-016, FR-025a), and no new NoteOn arrives for them.

**Consequence.** Hold a key, press Play: the pattern plays untransposed and at the default velocity until the key is pressed again.

**Evidence.** arpeggiator_core.h reset(): `physicalKeysHeld_ = 0; ... heldNotes_.clear();`. Measured with the real Processor: pattern 60 61 62 63, key 67 pressed while stopped, then Play: output 60 61 62 63 60 61 instead of 67 68 69 70 67 68.

**Suggested fix.** plugins/gradus/src/processor/processor.cpp, Processor::actOnHostCallFacts: replace `arpCore_.reset();` in the play-edge branch by `arpCore_.notifyTransportLoop();` (restarts pattern, lanes and step clock, keeps the held keys and the panic note-off). Tried on a copy of processor.cpp: output 67 68 69 70 67 68. Do it together with the finding that latched Live notes transpose the Sequencer: reset() hides that one today when the source is switched while stopped.

**Failing test.** TEST_CASE "Sequencer: a key held before Play transposes the pattern from its first step" in plugins/gradus/tests/unit/processor/source_mode_transpose_test.cpp, driving Gradus::Processor. Source = Sequencer, 4 steps 60..63, no rests, transport stopped; send NoteOn 67; run 10 blocks; set kPlaying with ppq 0; run 2 beats. Assert the emitted NoteOn pitches start 67, 68, 69, 70. Today: 60, 61, 62, 63.

**Also reported as.** july-fixes: F3 (Sequencer sibling): pressing Play forgets the held transposition key and its velocity. The F3 fix kept the held notes only for Live mode. On the transport rising edge in Sequencer mode the processor still calls arpCore_.reset(), which clears heldNotes_ and physicalKeysHeld_. In Sequencer mode those are the transposition root and the base velocity, and a key pressed while stopped (or held across stop and play) is still physically down. Fix proposed there: dsp/include/krate/dsp/processors/arpeggiator_core.h: add restartPatternKeepingKeys() that saves heldNotes_ and physicalKeysHeld_, calls reset(), and restores them; call it instead of arpCore_.reset() in Processor::actOnHostCallFacts (processor.cpp). reset() itself stays as it is for Ruinae.; process: Pressing Play forgets the held transposition key in Sequencer mode. The Sequencer play edge calls arpCore_.reset(), which also clears heldNotes_ and physicalKeysHeld_. The key that is physically down is the transposition root and the base velocity of the sequencer, and the host does not send it again. Fix proposed there: Same change as the previous finding: processor.cpp actOnHostCallFacts calls a new ArpeggiatorCore::requestTransportRestart() (wasPlaying_ = false) instead of reset(), so the pattern restarts at step 0 and heldNotes_ stays.

**Verification.** Round 1, confirmed: Traced from source: on the play edge in Sequencer mode Processor::actOnHostCallFacts calls arpCore_.reset() (plugins/gradus/src/processor/processor.cpp:359-360), and reset() sets physicalKeysHeld_ = 0 and runs heldNotes_.clear() (arpeggiator_core.h:331-334); nothing restores the keys. fireStep reads the root and base velocity only from heldNotes_ and falls back to 60 and 100 when it is empty (arpeggiator_core.cpp:529-550), so a key held across Play gives an untransposed pattern at velocity 100 until a new NoteOn, against FR-016 and FR-025a of spec 142. It is not a ruling: the code comment (processor.cpp:340-357) and the CHANGELOG entry for the Live fix (line 216) want only the pattern restart in Sequencer mode, and neither mentions dropping held keys; the core already restarts step and lanes by itself after a stop (arpeggiator_core.cpp:118-125). Medium, not high: the wrong pitch (heldNote - 60 semitones, every step) occurs each time, but only for keys already down when Play is pressed. Notes from a clip that start in the play call arrive after the reset, because the host-call facts act before the first key (processor.cpp:370), and pressing the key again recovers. I did not rerun the quoted 60 61 62 63 measurement and found no probe for it in specs/gradus-audit/probes; the verdict rests on the trace.

#### GRA-021 — Source Sequencer: the step is counted from Play, a loop or a locate, not taken from the song position, so the same bar gives different notes

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** sequencer | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.cpp:92-128`

**Problem.** The host position only drives the step edges (MusicalStepClock). Which step sounds is a counter: play edge and loop set every lane to step 0 wherever the song stands, and a forward locate while playing leaves every lane where it was. In addition, a start inside a step fires step 0 at once and step 1 at the next grid line. The July comments say that Play restarts the pattern; that is right only when Play starts on a multiple of the pattern length, so this needs a user ruling.

**Consequence.** A pattern whose length does not divide the start position (6 steps, or any start inside the bar) plays other notes when the song is started, looped or bounced from another place. A start just before a grid line gives two notes almost together, and the whole pattern is displaced afterwards.

**Evidence.** Measured with the real Processor, 1/8, 6 steps 60..65. At ppq 4.0: from 0 = pitch 62, from 2.0 = 64, from 1.49 = 60, from 0.995 = 61. Play from 1.49: 60@1.4900 61@1.5000. Locate from 2 to 9 while playing: 64@9.0 (position says 60). Loop 4 to 1: 60@1.0 (position says 62). Code: `if (transportLoopPending_) { ... resetLanes(); }`, `if (!wasPlaying_) { ... resetLanes(); }`; nothing handles a forward jump.

**Suggested fix.** arpeggiator_core.{h,cpp}, active only when sourceMode_ == Sequencer, the call is host-synced (tempo sync and valid ppq) and retriggerMode_ == Off; Live, Ruinae and free rate stay as they are. (1) Add `void seekLanesToStep(int64_t n)`: for each of the 10 lanes, with s = lane speed and w = lane swing: total = n * s (double), pairs = floor(total / 2), rem = total - 2 * pairs, advances = 2 * pairs + (rem >= 1 + w ? 1 : 0), accumulator = rem - (rem >= 1 + w ? 1 + w : 0), swing counter = advances & 1, position = advances mod length; loopCount_ = condition-lane advances / its length; swingStepCounter_ = n. Length jitter and the speed curve are ignored by the seek (they vary by design). ArpLane needs setPosition(size_t). n < 0 counts as 0. (2) In processBlockImpl on a play edge, on a loop, and when applyHostSync finds the host more than 2 samples from the clock with an unchanged step length (a locate): take n = the index of the first step edge at or after the host position (MusicalStepClock edge index from ppq 0; with swing, pair index * 2 plus the half), seek the lanes to n, and do not fire an off-grid step: let the clock fire step n at its own edge. Send the NoteOffs of sounding notes on a loop and on a locate as the loop branch does. Ruling question: start silent until the next grid line, or keep an immediate first step.

**Failing test.** TEST_CASE "Sequencer: the note at a song position does not depend on where playback started" in plugins/gradus/tests/unit/processor/sequencer_transport_gating_test.cpp. Processor, Source = Sequencer, 1/8, 6 steps 60..65, 120 BPM, ppq valid. Render from ppq 0, 1.0, 1.49, 2.0, plus one run that locates 2 to 9 while playing and one that loops from 4 to 1. Assert that every NoteOn on a grid line has pitch 60 + (llround(ppq / 0.5) mod 6), and that two NoteOns are never less than half a step apart. Today a start from 2.0 gives pitch 60 at 2.0 instead of 64.

**Verification.** Round 1, confirmed: Traced, not re-measured: the host position reaches only the step clock (plugins/gradus/src/processor/processor.cpp:420-422, arpeggiator_core.h:1243-1253, whose comment at 1082 says the note choice is not changed), while the play edge and a loop call resetLanes() and fire step 0 at once (arpeggiator_core.cpp:92-128), then sync to the grid right after that step (arpeggiator_core.cpp:394-397); the finding's pitches 62 / 64 / 60 / 61 at ppq 4.0 follow from this arithmetic, and so does the pair 60@1.49, 61@1.50. HostTransport::looped() (plugins/shared/src/processor/host_transport.h:129-136) sees only backward jumps, so a forward locate while playing re-syncs the clock and leaves the lanes where they were. The restart half is a documented decision: CHANGELOG.md:195 (Play restarts the sequencer pattern), the GMF-002 plan (pattern restart is intentional), the comment at arpeggiator_core.h:1064-1067, and specs/block-rate-audit/tasks/T3.38.md, which keeps the immediate first step; changing it needs a ruling. No document covers the forward locate or the note pair at an off-grid start. Patterns whose length divides the start position are unaffected, and Retrigger Beat re-aligns the lanes at every bar line (arpeggiator_core.cpp:319-323), but Retrigger defaults to Off (arpeggiator_params.h:138), so other lengths and off-grid starts play other notes; that makes it medium instead of high.

#### GRA-023 — Synced echoes keep the tempo of their source note: after a tempo change they run off the beat

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** echoes | **At:** `dsp/include/krate/dsp/processors/midi_note_delay.h:289-325`

**Problem.** The delay in samples is computed once, from the tempo at the source NoteOn, and all repeats get fixed sample times. advanceAndCompact only subtracts the block size, so a tempo change does not reach the waiting echoes.

**Consequence.** On a tempo change or a ramp the arp follows the new tempo and up to 16 waiting repeats per note keep the old one, so the two play against each other until the chain ends.

**Evidence.** Probe on the real Processor: 1/4 delay, one note at 0 s, tempo 120 to 60 BPM at 0.6 s. The echo NoteOns come at 0.500, 1.000, 1.500 and 2.000 s; a quarter at 60 BPM is 1 s, so after 0.6 s the beats lie 1 s apart. Code: `const float delayMs = calculateDelayMs(config, ctx.tempoBPM);` in scheduleEchoes is the only use of the tempo.

**Suggested fix.** midi_note_delay.h: mark each PendingEcho as synced. In process(), when ctx.tempoBPM differs from the tempo of the previous call and both are valid, scale by oldTempo / newTempo the noteOnRemaining and noteOffRemaining of each synced echo that has not sounded, and the noteOffRemaining of each synced echo that sounds. Clamp both tempos to kMinTempoSyncBPM..kMaxTempoSyncBPM, as noteToDelayMs does. Keep the scaled times in double and round once at emission, so a ramp does not add up rounding errors. Free echoes stay as they are. If the pool is changed to one waiting entry per chain, scale the chain's exact delay and its origin in the same place.

**Failing test.** TEST_CASE("MidiNoteDelay: waiting synced echoes follow a tempo change", "[MidiNoteDelay][tempo]") in dsp/tests/unit/processors/midi_note_delay_test.cpp: one NoteOn at 0, Synced 1/4, 4 repeats, 120 BPM for 0.75 s, then 60 BPM. Assert echo 1 at 0.5 s and echoes 2, 3 and 4 at 1.25, 2.25 and 3.25 s, each within 2 samples. The same run in Free mode at 500 ms gives 0.5, 1.0, 1.5 and 2.0 s.

**Verification.** Round 1, confirmed: scheduleEchoes computes the delay once from ctx.tempoBPM and stores fixed sample countdowns for every repeat (midi_note_delay.h:289-340), and no other tempo use reaches waiting echoes. I found no ruling that makes this intended; it needs a tempo change or ramp while synced echoes are pending.

#### GRA-025 — Scrolled-out Delay lane knobs reappear over the row labels after any parameter sync

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** editor-wiring | **At:** `plugins/gradus/src/ui/midi_delay_lane_editor.h:674-684`

**Problem.** repositionControls hides scrolled-out columns, but updateColumnVisibility sets the six parameter controls of an active step visible without testing the viewport. Every sync (kDirtyMidiDelayLane, also raised by the user's own knob edit) calls setStepValue(kActive) for all 32 steps, which calls it.

**Consequence.** With more than 10 steps, after scrolling, turning any knob or receiving automation brings the hidden left column back over the ACTIVE/TIME/FB labels, where it takes clicks and edits a step that is not on screen.

**Evidence.** controlPtrs_[static_cast<size_t>(idx)]->setVisible(active); // updateColumnVisibility. One step scrolled out: xMid = 40 - 37.6 + 18.8 = 21.2 px, inside the 40 px label margin.

**Suggested fix.** midi_delay_lane_editor.h, updateColumnVisibility: combine `active` with the same inViewport test repositionControls uses (current scrollOffsetPx_ and column width). Keep: toggling ACTIVE on a visible step shows and hides its column at once, and a host sync keeps the scroll position.

**Failing test.** TEST_CASE "MidiDelayLaneEditor: sync does not show scrolled-out columns", plugins/gradus/tests/unit/ui: 16 active steps, scroll by wheel to the end, call setStepValue(0, kActive, 1.0f); assert that step 0's TIME control is not visible.

**Verification.** Round 1, confirmed: updateColumnVisibility (plugins/gradus/src/ui/midi_delay_lane_editor.h:676-684) shows the six parameter controls with no viewport test, and setStepValue(kActive) calls it (:160-161), unlike repositionControls (:660-668). Any delay step parameter raises kDirtyMidiDelayLane (controller/controller_view_sync.cpp:95-101), whose sync rewrites the step values, and setNumSteps returns early at an unchanged length (:172-174), so the scroll offset survives. With more than 10 active steps, scrolled-out controls therefore become visible again; traced in source, not run in an editor.

#### GRA-026 — Copy/Paste on the Delay lane carries only the Feedback row

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** editor-wiring | **At:** `plugins/gradus/src/controller/controller_arp.cpp:109-183`

**Problem.** The Delay lane header offers Copy and Paste, but the clipboard holds one value per step and the Delay lane maps it to Feedback only; Active, Sync, Time, Decay, Pitch and Gate are neither copied nor pasted.

**Consequence.** Copy, change or shift the lane, then Paste: only feedback and length come back, and the other six rows silently keep the changed values.

**Evidence.** midi_delay_lane_editor.h getNormalizedStepValue: return getStepValue(step, KnobRow::kFeedback); controller_arp.cpp: kArpMidiDelayFeedbackStep0Id  // MIDI Delay: use feedback as primary step value

**Suggested fix.** controller_arp.cpp, onLaneCopy/onLanePaste: when the lane is the Delay lane and the clipboard source is the Delay lane, store and apply all 7 rows (beginEdit/performEdit/endEdit per parameter, then the length). Keep: pasting a one-row clipboard from another lane behaves as now, and the clipboard stays one per controller.

**Failing test.** TEST_CASE "Gradus: Delay lane paste restores every row", plugins/gradus/tests/unit: set the Time and Pitch of step 1, copy, change them, paste; assert both parameters hold the copied values.

**Verification.** Round 1, confirmed: The Delay lane editor's getNormalizedStepValue and setNormalizedStepValue read and write only KnobRow::kFeedback (midi_delay_lane_editor.h:308-314), and onLaneCopy/onLanePaste move only that value plus the length under the Feedback base ID (controller_arp.cpp:66, 89-142). The header offers Copy and Paste on this lane (CHANGELOG.md:18), so the other six rows are silently not carried.

#### GRA-027 — Piano-roll drag paint skips the column where the drag starts

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** editor-wiring | **At:** `plugins/gradus/src/ui/piano_roll_view_logic.h:253-276`

**Problem.** Mouse down edits nothing, drag painting excludes the start step, and mouse up resolves the start step only if nothing else was painted.

**Consequence.** Dragging from step 1 to step 6 places notes on steps 2 to 6 and leaves step 1 a rest (or at its old pitch), so the sequence is missing its first note.

**Evidence.** if (stepUnderCursor == dragStartStep_) return PendingEdit{}; ... if (state_ == State::kDragging && lastPaintedStep_ == -1 && dragStartStep_ >= 0) { // single click only

**Suggested fix.** piano_roll_view_logic.h / piano_roll_view.h onMouseMoved: on the first move into another column also apply {dragStartStep_, dragPitch_, isRest=false}. Keep: a click without movement still toggles rest (FR-030), a drag never toggles to rest, each edit has its own beginEdit/endEdit.

**Failing test.** TEST_CASE "PianoRollView: drag paint includes the start step", plugins/gradus/tests/unit/ui/piano_roll_view_test.cpp: mouse down on a resting step 0, move to step 3, release; assert the rest flag of step 0 is 0 and its pitch is the pressed pitch.

**Verification.** Round 1, confirmed: onMouseDown only records the start (plugins/gradus/src/ui/piano_roll_view_logic.h:224-229), onMouseMovedDragging skips the start step (:253-259), and onLeftMouseUp resolves it only if nothing else was painted (:267-273); the view adds no other edit (piano_roll_view.h:117-183). This contradicts specs/142-gradus-piano-roll-sequencer/spec.md:60 (a drag from step 0 to 5 sets steps 0..5) and FR-031.

#### GRA-028 — F4/GMF-001 (incomplete): a release still waiting in the deferred queue is lost by deactivate and reactivate

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** july-fixes | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.h:295-310`

**Problem.** A humanized step that replaces a sounding chord or ratchet queues the old notes' NoteOffs in deferredEvents_ (up to 20 ms later) and removes those notes from currentArpNotes_. resetRetainingPanicNoteOff keeps only the panic flags and currentArpNotes_, then reset() zeroes deferredEventCount_. setActive(true) and setupProcessing both use it, so emitPanicNoteOffs never sees the queued release.

**Consequence.** Deactivating within the humanize delay of such a step (humanize above 0, overlapping gate) leaves the old notes hanging on the MIDI output.

**Evidence.** `const auto savedNotes = currentArpNotes_; ... reset();` with reset(): `deferredEventCount_ = 0;`; fireStep releases at humanizedSampleOffset through releaseArpNote -> emitOrDefer and then retainUnreleasedArpNotes drops the notes from tracking.

**Suggested fix.** arpeggiator_core.h resetRetainingPanicNoteOff(): when panic is set, copy the NoteOff entries of deferredEvents_ before reset() and restore them (deferred NoteOns stay dropped); flushDeferredEvents then emits them in the panic discharge.

**Failing test.** TEST_CASE "Deferred releases survive resetRetainingPanicNoteOff", dsp/tests/unit/processors (arpeggiator core tests): gate 150 %, humanize 1, chord lane steps of different roots; process until a step has emitted no NoteOff yet for the previous chord (release deferred), then requestPanicNoteOff(), resetRetainingPanicNoteOff(), process; assert every NoteOn ever emitted has a NoteOff.

**Also reported as.** process: A deactivation drops a release that is deferred by Humanize. resetRetainingPanicNoteOff() saves currentArpNotes_ but not the NoteOffs that wait in deferredEvents_ for a positive humanize offset. Fix proposed there: Before the reset, append the pitch of every deferred NoteOff (and every pending one) that is not yet in savedNotes.

**Verification.** Round 1, confirmed: setActive(false) only calls requestPanicNoteOff (plugins/gradus/src/processor/processor.cpp:133), and the next activation runs resetRetainingPanicNoteOff (dsp/include/krate/dsp/processors/arpeggiator_core.h:295-310), which saves currentArpNotes_ but lets reset() zero deferredEventCount_ (arpeggiator_core.h:327). A humanize-delayed release sits only in deferredEvents_ after releaseArpNote (arpeggiator_core.h:1479-1492) and the note is already dropped from tracking, so its NoteOff is lost. The window is short (deactivation within the humanize delay of such a step), hence medium.

#### GRA-029 — A pinned step still expands to a chord: the pin note plays as a triad when the chord lane has one

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lanes | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.cpp:960-963`

**Problem.** The pin sets result.count = 1, and its comment says 'chord expansion disabled for pinned steps', but the chord expansion only tests the chord type, the arp mode and result.count == 1, which the pin has just made true. The extra chord notes then also bypass pitch, transpose and range, because those stages skip pinned steps.

**Consequence.** A pinned bass or pedal note comes out as a chord. The plugin page promises a fixed MIDI note.

**Evidence.** Pin note 36, step 0 pinned, chord lane Triad: '0 ON 36v100, 0 ON 40v100, 0 ON 43v100'.

**Suggested fix.** ArpeggiatorCore::fireStep: add '&& !isPinnedStep' to the condition 'chordType != ChordType::None && arpMode_ != ArpMode::Chord && result.count == 1'. Ruinae has no pinned steps, so its output does not change.

**Failing test.** TEST_CASE("Arp Chord Lane: a pinned step plays only the pin note", "[processors][arpeggiator_core][chord][pin]") in dsp/tests/unit/processors/arpeggiator_core_scalechord_test.cpp: pin 36, step 0 of a 2-step pitch lane pinned, chord lane Triad: pinned steps give exactly one NoteOn (36), the other steps give three.

**Also reported as.** lit-harmony: A pinned step still plays the chord lane: the Pin Note comes out as a chord. The pin branch sets result.count = 1 and its comment says 'chord expansion disabled for pinned steps', but the chord expansion condition does not test isPinnedStep. Because count is 1, the pinned note is always expanded. In Chord mode, where the chord lane is skipped, the pinned step is a single note. Fix proposed there: dsp/include/krate/dsp/processors/arpeggiator_core.cpp, fireStep: add '!isPinnedStep &&' to the chord expansion condition at line 960.

**Verification.** Round 1, confirmed: The pin branch sets result.count = 1 under a comment saying chord expansion is disabled (arpeggiator_core.cpp:565-572), but the expansion at :960-962 tests only chord type, arp mode and count, and then generates from the pin note. Pitch and transpose (:983, :1008) and range are skipped for pinned steps, so a pinned step with a chord lane value plays a chord, contrary to the 'fixed MIDI note' on the plugin page (docs/index.html:102). It needs both Pin and the Chord lane in use.

#### GRA-030 — Range Wrap and Clamp run after the scale stages and put notes out of the scale

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lanes | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.cpp:1040-1048`

**Problem.** The range mapping is the last pitch stage. Wrap folds by the width of the range ((note - lo) % span), not by octaves, so unless the range is exactly 12 or 24 semitones wide the folded note is another pitch class. Clamp returns the range limit itself, whatever the scale. Nothing quantises afterwards.

**Consequence.** With a scale set, pitch lane, transpose and chord notes are diatonic, and the range mapping then plays wrong notes. The same happens to chord tones without a scale. The factory presets with Wrap use 24-48 and 36-96 (tools/gradus_preset_generator.cpp:2511, 2879), which are 25 and 61 semitones wide, so each fold there is off by a semitone. Ruinae shares the code but has no parameter for this, so its output does not change.

**Evidence.** C natural minor, range 60-75 Wrap, key 60, pitch lane degrees 0..11: degree 10 (F5 = 77) comes out as '60000 ON 61' (C#), which is not in C minor.

**Suggested fix.** ArpeggiatorCore::fireStep, range mapping: Wrap: while note < lo add 12, while note > hi subtract 12; if the result is outside [lo, hi] (range narrower than an octave) keep today's modulo. Clamp: after std::clamp, if a non-chromatic scale is set and the note moved, step from the limit into the range until scaleHarmonizer_.getScaleDegree(note) >= 0, at most span steps. Presets with Wrap change pitch: compare them before and after.

**Failing test.** TEST_CASE("ArpeggiatorCore: range Wrap and Clamp keep the scale", "[processors][arpeggiator_core][range][scale]") in dsp/tests/unit/processors/arpeggiator_core_scalechord_test.cpp: C natural minor, range 60-75, pitch lane 0..11: every NoteOn is inside 60-75 and getScaleDegree(note) >= 0, for Wrap and for Clamp (also range 49-61); Wrap keeps the pitch class of the unwrapped note.

**Verification.** Round 1, confirmed: Range mapping is the last pitch stage (arpeggiator_core.cpp:1032-1067), after scale pitch and transpose, with no quantisation after it: Wrap folds by hi-lo+1 and Clamp returns the raw limit. The factory ranges 24-48 and 36-96 with Wrap (gradus_preset_generator.cpp:2511, 2879) are 25 and 61 semitones wide, so a folded note changes pitch class; it only affects notes that leave the range.

#### GRA-031 — A lane speed curve slows the lane down: at 1x and depth 100 % a sine curve runs at 0.35x on average

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lanes | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.cpp:611-629`

**Problem.** The curve multiplies the speed by 1 + offset as a function of the lane position. The lane stays longer on the positions where it is slow, so the mean speed is the harmonic mean of the curve, which is always below the centre speed even for a curve that is symmetrical around it.

**Consequence.** A lane set to 1x with a curve does not loop in its displayed length and drifts against the lanes of the same length, more with more depth. Factory presets with speed curves are affected. Ruinae shares the code but has no parameter for this, so its output does not change.

**Evidence.** 16-step lane, speed 1x, 4800 arp steps: sine 0.883x at depth 50 % and 0.350x at 100 %; triangle 0.913x and 0.520x; saw 0.907x and 0.497x.

**Suggested fix.** ArpeggiatorCore: normalise the curve so that one loop takes length / speed arp steps. In advanceLaneBySpeed scale the curved speed by the mean of 1 / (1 + offset) over the steps of the lane (offset clamped to >= -0.9 first); the mean is at most 32 table reads, cached per lane and recomputed when the table, the depth or the length changes (a dirty flag set by consumePendingCurveTables and when the loaded depth differs from the cached one). Clamp the result to 0.1..8 as today. This changes existing patterns with a curve in Gradus, so ask the user first.

**Failing test.** TEST_CASE("ArpeggiatorCore: a speed curve keeps the lane's mean speed", "[processors][arpeggiator_core][lanes][curve]") in dsp/tests/unit/processors/arpeggiator_core_lanes_test.cpp: pitch lane length 16, speed 1x, sine, triangle and saw tables at depth 0.5 and 1.0, 4800 arp steps: loops x 16 / steps is 1.0 +- 0.05; at speed 0.5x it is 0.5 +- 0.03.

**Verification.** Round 1, confirmed: arpeggiator_core.cpp:618-629 multiplies the speed by 1+offset according to the lane position, so the time per loop follows the mean of the reciprocal and the average speed falls below the set speed; my hand calculation for a 16-step sine at depth 1 with the 0.1 clamp gives about 0.35x, matching the finding. The CHANGELOG describes the speed as the 'center' with accelerando and ritardando within each cycle, and states no decision that the loop gets longer. Factory presets enable curves at depth 0.2 to 0.85 (gradus_preset_generator.cpp:2698-2975).

#### GRA-032 — A strum longer than the step drops the last chord notes without a trace

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lanes | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.h:1594-1625`

**Problem.** prepareStrumOffsets spreads the chord over the full strum time whatever the step length. Strummed NoteOns past the next step are still in the deferred queue when that step calls releaseArpNote, which deletes every deferred NoteOn of that pitch at or after the release. The NoteOffs for these notes, which never sounded, are still sent.

**Consequence.** At fast rates the top notes (Up) or the root (Down) of the chord never sound. Strum goes to 100 ms; a 1/32 at 120 BPM is 62.5 ms, a 1/16 at 160 BPM 94 ms. Ruinae shares the code but has no parameter for this, so its output does not change.

**Evidence.** 9th chord, strum 100 ms, 1/32 at 120 BPM: NoteOns only for 60, 64, 67; 70 and 74 never sound but each step sends 'off 74' and 'off 70' (balance 70: -2, 74: -2 after three steps).

**Suggested fix.** ArpeggiatorCore::prepareStrumOffsets: take the length the chord has to fit in (currentStepDuration_, or ratchetSubStepDurations_[0] when ratchetCount > 1) and limit totalSamples to 0.75 x that length minus the positive humanize offset (floor 0), so the last note starts inside its own step. Strums shorter than that keep their exact time.

**Failing test.** TEST_CASE("ArpeggiatorCore: every strummed chord note sounds inside its step", "[processors][arpeggiator_core][strum]") in dsp/tests/unit/processors/arpeggiator_core_scalechord_test.cpp: 9th chord, strum 100 ms, 1/32 at 120 BPM, all four directions: each full step gives 5 NoteOns and NoteOns equal NoteOffs per pitch. Section: strum 20 ms at 1/16 keeps its exact offsets.

**Verification.** Round 1, confirmed: prepareStrumOffsets spreads the full strum time whatever the step length (arpeggiator_core.h:1594-1625), and later NoteOns wait in the deferred queue. The next chord step calls releaseArpNote on every tracked note, which erases deferred NoteOns due at or after it and still sends the NoteOff (arpeggiator_core.h:1479-1492). So with a strum longer than the step (100 ms against 62.5 ms) the last notes never sound; Gradus exposes strum (processor.cpp:1117).

#### GRA-033 — Walk and Markov are not walks over the octave range: with Octave Range above 1 every step jumps to another octave

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lit-generative | **At:** `dsp/include/krate/dsp/primitives/held_note_buffer.h:583-607, 757-770`

**Problem.** Walk chooses its next note by a step of one in the held notes, but the octave is a separate counter that goes round 0, 1, .. range-1 on every call. The melody is the sum of both, so the octave counter dominates it. Markov does the same. The fixed rotation is in the code on purpose ('advance octave per call'); its effect on the modes that are defined by small steps or self-loops is not documented.

**Consequence.** Manual: 'Walk: move up or down one note from the current position'. With range 2 each step instead leaps about an octave, in a regular low / high alternation, and Walk sounds like Random. The held-note repeats of the Minimal Markov preset become octave jumps. Both Walk factory presets (Random Walk Drift, range 3; Chaos Matrix, range 2) and both Markov ones (range 2) are affected.

**Evidence.** Code: `result.notes[0] = applyOctave(pitched[walkIndex_].note, octaveOffset_); ... advanceOctaveSequentialAscending();` on every call. Measured, 1000000 steps, Walk on 3 held keys within a third: mean leap 1.33 semitones at range 1 and 12.01 at range 2; repeats 33 % and 0 %. Random on the same keys at range 2: 12.00 semitones, 0 %.

**Suggested fix.** held_note_buffer.h, NoteSelector::advanceWalk, Sequential octave mode: let walkIndex_ run over the ladder of size * octaveRange_ positions (clamped at both ends as now) and play pitched[p % size] in octave p / size; do not step octaveOffset_. Interleaved follows the Octave Mode finding in modes.json. For Markov change the octave only when the sampled degree wraps or differs from the last one, or document the rotation; this is a choice for the user. The Gradus reference output of Walk presets changes.

**Failing test.** TEST_CASE("NoteSelector - Walk moves one rung at a time over the octave range", "[note_selector_random_walk]") in dsp/tests/unit/primitives/held_note_buffer_test.cpp: seed 42, mode Walk, keys 60 64 67, range 2, Sequential, 1000 steps. Ladder 60 64 67 72 76 79: two consecutive notes are never more than one rung apart, and all six are played. Today nearly every pair is two or more rungs apart.

**Sources.** J. M. McBride et al., Information and motor constraints shape melodic diversity across cultures, 2025, arXiv:2408.12635v4, results paragraph 'Scalar motion dominates in melodies' and Fig. 5B: pitch movement in melodies primarily consists of small intervals; V. Dawin and D. Volchenkov, Markov chain analysis of musical dice games, 2010, arXiv:1004.4198, section 2: transition matrices of a single voice are dominated by a region along the main diagonal

**Verification.** Round 1, confirmed: advanceWalk steps walkIndex_ by one but also rotates octaveOffset_ on every call (held_note_buffer.h:587-597), and Markov does the same (:752-770), so with range above 1 consecutive notes alternate octaves. The code comment shows the per-call rotation is deliberate, but spec 069 (User Story 4, assumption at line 225) describes Walk as continuous melodic movement, and Gradus Walk/Markov factory presets use range 2 or more (gradus_preset_generator.cpp Jazz Improv, Meditative Loops). The Gradus manual sentence the finding quotes was not found in plugins/gradus/docs.

#### GRA-034 — Drop-2 on a ninth chord in first or second inversion drops the wrong voice: the array is no longer in pitch order

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lit-harmony | **At:** `dsp/include/krate/dsp/core/chord_generator.h:163-215`

**Problem.** applyInversion puts the raised note at the end of the array. In a ninth chord the 9th (root + 14) lies above the raised root (root + 12), so after an inversion the array is not sorted. applyVoicing takes index count - 2 as the second voice from the top. In first inversion that is the 9th, the top voice; in second inversion it is the raised root, the third voice from the top. Root position and third inversion are right.

**Consequence.** First inversion C maj9 with Drop-2 comes out as 62 64 67 71 72: the top voice is removed and becomes a whole-tone cluster in the bass, instead of 60 64 67 71 74. Second inversion drops the C (60) instead of the D (62). Two of the four inversions of every 9th chord have the wrong bass note. Spread is affected too, since it picks odd indices of the same unsorted array.

**Evidence.** chord_generator.h:181 'chord.notes[chord.count - 1] = static_cast<uint8_t>(raised);' and :210 'size_t dropIdx = count - 2;'. Measured, C major: inv1 close 64 67 71 74 72, drop2 64 67 71 62 72; inv2 close 67 71 74 72 76, drop2 67 71 74 60 76.

**Suggested fix.** dsp/include/krate/dsp/core/chord_generator.h, applyInversion: after the rotation loop sort the valid notes: std::sort(chord.notes.begin(), chord.notes.begin() + std::min(chord.count, chord.notes.size())). Triads and 7ths of 7-degree scales are already sorted, so their results do not change. Sort inside the loop, after each rotation, so that the next inversion always raises the lowest note (pentatonic 9ths need this).

**Failing test.** TEST_CASE("ChordGenerator: Drop-2 on an inverted ninth drops the second-highest voice", "[chord-generator]") in dsp/tests/unit/core/chord_generator_test.cpp: C major ninth on 60; First inversion + Drop2, sorted, equals {60, 64, 67, 71, 74}; Second inversion + Drop2, sorted, equals {62, 67, 71, 72, 76}; and after applyInversion alone the notes are ascending for every ChordType and inversion.

**Sources.** Lipyanskiy, Harmony and Duality: An introduction to music theory, arXiv:2309.10719v4, 2026, section 3.2: 'drop 2: remove the second-highest note from the right hand and move it to the left', with the melody as the top note of the chord; the top note stays. Full text read.; Adegbija, jazznet: A Dataset of Fundamental Piano Patterns for Music Audio Machine Learning Research, arXiv:2302.08632, 2023, section 2 and Figure 1: a scale is ordered by frequency and inversions are rearrangements of the chord. Full text read.

**Also reported as.** measured: Drop 2 and Spread take the wrong note after an inversion when the chord is wider than an octave. applyInversion puts the raised note at the end of the array. In a ninth chord (and a 7th in a pentatonic scale) the raised root is below the ninth, so the array is no longer in pitch order, while applyVoicing counts 'second from top' and 'odd notes' by array position. Fix proposed there: chord_generator.h, applyInversion: after each rotation sort chord.notes from begin to begin + min(count, size), so that the next rotation raises the lowest note and applyVoicing sees pitch order.

**Verification.** Round 1, confirmed: applyInversion appends the raised note at the end (chord_generator.h:170-182) and applyVoicing takes index count-2 (:209-213); for a 9th the array is then out of pitch order, and hand tracing gives C maj9 first inversion + Drop2 = 64 67 71 62 72 and second inversion = 67 71 74 60 76. The path is live (arpeggiator_core.cpp:964-968, Voicing dropdown at editor.uidesc:209) with no sort in between. Limited to 9ths (and other chords wider than an octave) with inversion 1 or 2 plus Drop2 or Spread.

#### GRA-035 — Strum on a Drop-2, Spread or Random voicing does not run from low to high

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lit-harmony | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.cpp:960-978`

**Problem.** applyVoicing moves notes by an octave in place and fireStep copies them in array order. prepareStrumOffsets spaces the strum by array index, so after Drop-2 or Spread the order of the strum is not the order of pitch.

**Consequence.** Strum Up plays a C triad as 60, 52, 67 (Drop-2) or 60, 76, 67 (Spread): the sweep jumps up and down. Every strummed lane chord with these two voicings is affected, with up to 100 ms between the notes, so it is clearly heard. The factory presets Guitar Strum Groove and Full Kitchen Sink use Spread with a strum.

**Evidence.** arpeggiator_core.cpp:974 'result.notes[ci] = chord.notes[ci];' and arpeggiator_core.h:1620 'static_cast<float>(i)                   // Up'. Measured, 48 kHz, strum 40 ms, direction Up, triad on 60: Drop-2 NoteOn 60@0, 52@960, 67@1920; Spread 60@0, 76@960, 67@1920.

**Suggested fix.** dsp/include/krate/dsp/processors/arpeggiator_core.cpp, fireStep, chord expansion: after applyVoicing(...) sort chord.notes[0..count) ascending with std::sort before the copy into result (all velocities are equal there, so nothing else has to move). Do it here and not in applyVoicing, because chord_generator_test.cpp pins the voiced notes by index. Chord mode is already sorted by pitch (byPitch).

**Failing test.** TEST_CASE("Arp Chord Lane: Strum Up plays voiced chords from low to high", "[arpeggiatorcore][chord][strum]") in dsp/tests/unit/processors/arpeggiator_core_scalechord_test.cpp: 48 kHz, Chromatic, held 60, chord lane Triad, setStrumTime(40), direction 0: for Drop2 the NoteOns ordered by sampleOffset are 52, 60, 67 and for Spread 60, 67, 76; direction 1 gives the reverse.

**Verification.** Round 1, confirmed: applyVoicing moves Drop2 and Spread notes by an octave in place (chord_generator.h:208-224), fireStep copies them in array order with no sort (arpeggiator_core.cpp:972-977), and prepareStrumOffsets times them by array index (arpeggiator_core.h:1619-1623). A Drop2 triad therefore strums 60, 52, 67. Factory presets combine Spread with strum (gradus_preset_generator.cpp:2330-2333, 2599-2600).

#### GRA-037 — Source Sequencer: the chord and inversion lanes are dead when the ignored Mode control was left on Chord

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lit-harmony | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.cpp:960-962`

**Problem.** The chord expansion is skipped for arpMode_ == ArpMode::Chord, because that mode already plays all held notes. In Sequencer mode there is always one pattern note and Mode is meant to do nothing (it is in source_mode_disable_list.h), but the check does not look at seqMode.

**Consequence.** Whoever switches from Live with Mode = Chord to Source = Sequencer gets single notes whatever the chord, inversion and voicing controls say. The Mode control that causes it is dimmed as inactive.

**Evidence.** arpeggiator_core.cpp:961 'arpMode_ != ArpMode::Chord &&'. Measured, Sequencer, pattern step 60, chord lane Triad: Mode Up gives NoteOn 60, 64, 67; Mode Chord gives NoteOn 60 only.

**Suggested fix.** dsp/include/krate/dsp/processors/arpeggiator_core.cpp, fireStep line 961: change the term to '(seqMode || arpMode_ != ArpMode::Chord)'; seqMode is already a local of the function.

**Failing test.** TEST_CASE("Sequencer mode plays the chord lane whatever the arp Mode", "[arpeggiatorcore][sequencer][chord]") in plugins/gradus/tests/unit/processor/arpeggiator_core_sequencer_test.cpp: pattern {60}, chord lane Triad, for every ArpMode value: the first step has the NoteOns 60, 64, 67.

**Also reported as.** lanes: In Sequencer mode the chord lane does nothing when the (inactive) Pattern menu stands on Chord. The chord expansion is skipped when arpMode_ == ArpMode::Chord, because Live Chord mode already plays all held notes. In Sequencer mode the arp mode is not used, and its control is on the disabled list, but the test does not look at the source mode. Fix proposed there: ArpeggiatorCore::fireStep: change the condition to '(seqMode || arpMode_ != ArpMode::Chord)'. Ruinae has no Sequencer source, so its output does not change.; sequencer: Arp Mode = Chord switches the Chord lane off in Source Sequencer (spec 142 FR-022). The chord expansion is skipped when arpMode_ == ArpMode::Chord, because in Live that mode already plays all held notes. The test has no seqMode exception, so a Live setting that must be ignored in Sequencer mode turns off the Chord and Inversion lanes. Fix proposed there: dsp/include/krate/dsp/processors/arpeggiator_core.cpp, fireStep: change the condition to `(seqMode || arpMode_ != ArpMode::Chord)`.

**Verification.** Round 1, confirmed: The chord expansion is gated on arpMode_ != ArpMode::Chord with no seqMode exception (arpeggiator_core.cpp:960-962), and the processor applies the mode to the engine regardless of source (processor.cpp:941). kArpModeId is on the Sequencer disable list (source_mode_disable_list.h:31), while spec 142 FR-020 requires the Chord and Inversion lanes to apply in Sequencer mode. It needs Mode to have been left on Chord.

#### GRA-038 — The preset generator has wrong numbers for Phrygian and Mixolydian: two factory presets play another scale than intended

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lit-harmony | **At:** `tools/gradus_preset_generator.cpp:345-346`

**Problem.** The constants are kScalePhrygian = 5 and kScaleMixolydian = 7, but the state holds ScaleType values, where 5 is Mixolydian, 6 Phrygian and 7 Lydian. Older presets in the same file use the right numbers (line 1149 '= 6;  // Phrygian', line 1192 '= 5; // Mixolydian').

**Consequence.** Bass Register Lock, meant to be E Phrygian (E F G A B C D), runs in E Mixolydian (E F# G# A B C# D), where 3 of the 7 notes differ and the minor bass line becomes major. Evolving Haze, meant to be D Mixolydian, runs in D Lydian (G# and C# for G and C).

**Evidence.** gradus_preset_generator.cpp:345 'static constexpr int32_t kScalePhrygian   = 5;', :346 'static constexpr int32_t kScaleMixolydian = 7;', used at :2532 (Bass Register Lock) and :2432 (Evolving Haze); the shipped files hold scaleType 5 with root 4 and scaleType 7 with root 2 (read at byte 928); scale_harmonizer.h:53-55 'Mixolydian = 5', 'Phrygian = 6', 'Lydian = 7'.

**Suggested fix.** tools/gradus_preset_generator.cpp: define the scale constants from the enum, for example static_cast<int32_t>(Krate::DSP::ScaleType::Phrygian), so that Phrygian is 6 and Mixolydian 5; regenerate the two presets plugins/gradus/resources/presets/Arp v1.5/Bass_Register_Lock.vstpreset and Evolving_Haze.vstpreset and name the changed sound in the CHANGELOG.

**Failing test.** TEST_CASE("Factory presets Bass Register Lock and Evolving Haze hold their scale", "[gradus][presets]") in plugins/gradus/tests/unit/vst/preset_browser_load_test.cpp: load both files through Processor::setState and check scaleType == static_cast<int>(ScaleType::Phrygian) with rootNote 4, and ScaleType::Mixolydian with rootNote 2.

**Also reported as.** parameters: Generator scale constants are off: Phrygian writes Mixolydian, Mixolydian writes Lydian. kScalePhrygian = 5 and kScaleMixolydian = 7, but the ScaleType enum has Mixolydian = 5, Phrygian = 6, Lydian = 7. Fix proposed there: Set kScalePhrygian = 6 and kScaleMixolydian = 5, fix the comment, regenerate.

**Verification.** Round 1, confirmed: tools/gradus_preset_generator.cpp:345-346 sets Phrygian=5 and Mixolydian=7, while dsp/include/krate/dsp/core/scale_harmonizer.h has Mixolydian=5, Phrygian=6, Lydian=7, and setScale stores the raw value (:307-310). The shipped Bass_Register_Lock and Evolving_Haze files hold 5/root 4 and 7/root 2 at byte 928, and the load path only clamps to 0..15 (parameters/arpeggiator_params.h:1805).

#### GRA-039 — GMF-009 (ratchet sibling): Humanize moves only the first hit of a ratchet, so the burst is uneven and at fast rates the first hit sounds after the second

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lit-rhythm | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.cpp:1169-1190`

**Problem.** The first sub-step is struck at humanizedSampleOffset (up to 20 ms late), but sub-steps 2 to 4 are timed by ratchetSubStepDurations_ from the unhumanized step. Measured microtiming displaces a played note and its neighbours together (neighbouring deviations are positively correlated); here the first gap alone shrinks by the whole delay. The delay is a fixed time that is not limited by the sub-step length.

**Consequence.** With high Humanize a ratcheted step stumbles on its first hit. When a sub-step is shorter than the delay, the first hit, which is the loudest with Ratchet Decay, is played after the second one.

**Evidence.** Measured with the real ArpeggiatorCore, ratchet 4, decay 40 %, Humanize 100 %: at 1/16 and 120 BPM the first gap falls from 31.2 to as little as 11.3 ms and is below half its length in 10 % of the steps; at 1/32 and 120 BPM (sub-step 15.6 ms) the first hit is not the first to sound in 512 of 4800 steps (11 %). At Humanize 50 % and 1/32 the smallest first gap is 5.6 ms. Code: `.sampleOffset = humanizedSampleOffset + strumOffsetFor(emittedNoteOns)` against `samplesUntilSubStep = ratchetSubStepDurations_[ratchetSubStepIndex_] - ratchetSubStepCounter_`.

**Suggested fix.** arpeggiator_core.cpp, fireStep: for ratchetCount > 1 limit the positive delay to half of the shortest sub-step, and after computeSwungSubStepDurations add that delay (humanizedSampleOffset - sampleOffset) to ratchetSubStepDurations_[0], so that the whole burst moves together and the last hit still starts inside the step. This also removes the cut second hit that july-fixes.json reports as the GMF-009 ratchet sibling; do both in one change.

**Failing test.** TEST_CASE("Humanize moves a ratchet burst as a whole", "[processors][arpeggiator_core]") in dsp/tests/unit/processors/arpeggiator_core_spicehuman_test.cpp: ratchet 4, decay 40 %, humanize 1, at 1/16 and 1/32, 120 BPM, 200 steps; assert that in every step the four note-ons come in the order of falling velocity and that their three gaps are equal within 1 sample.

**Sources.** Datseris et al., Does it Swing?, 2019 (arXiv 1904.03442), Table 1 (correlation of the deviations of neighbouring notes)

**Also reported as.** lanes: Humanize delays the first ratchet hit past the second one at short sub-steps. The late offset (up to 20 ms) is not limited to the first sub-step's length, and only the first hit is moved. Fix proposed there: ArpeggiatorCore::fireStep: with ratchetCount > 1, limit humanizedSampleOffset - sampleOffset to half the first sub-step duration.; july-fixes: GMF-009 (ratchet sibling): a humanize-delayed first sub-step releases late and cuts the next sub-step. The first ratchet sub-step's NoteOff is measured from its humanized onset (scheduleGate), but later sub-steps stay on the unhumanized grid and fireSubStep neither releases nor cancels the pending off of the same pitch before re-striking it. Once the delay exceeds the gap between gate end and next sub-step, the old NoteOff lands inside sub-step 1. Fix proposed there: arpeggiator_core.cpp fireStep, ratchet path: cap the first sub-step's scheduled release (humanize delay plus gate) at ratchetSubStepDurations_[0] plus the strum offset, minimum 1 sample, when the gate itself does not exceed the sub-step.

**Verification.** Round 1, confirmed: arpeggiator_core.cpp:1092 delays only the step onset (up to 20 ms); the first ratchet NoteOn uses humanizedSampleOffset (1180) while ratchetSubStepCounter_ starts at 0 on the step grid and fireSubStep strikes at the unhumanized sampleOffset (403ff). So the first gap shrinks by the delay, and at 1/32 and 120 BPM (750-sample sub-step, delay up to 960) the first hit can sound after the second; the quoted figures agree with this arithmetic.

#### GRA-040 — Gate above 100 % has no effect when the chord lane (or Chord mode) plays: every chord ends at the next step

**Severity:** medium | **Verdict:** PLAUSIBLE | **Hunter:** measured | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.cpp:1263-1292`

**Problem.** The chord path cancels the pending NoteOffs of all sounding notes and releases them at the new chord. The single-note path releases only a pitch that is struck again and leaves the other notes their overlapping gate.

**Consequence.** Turning a chord type on changes legato overlap into a plain 100 % gate; the upper half of the Gate knob and of the gate lane (100 to 200 %) is dead for chords.

**Evidence.** Code: 'cancelPendingNoteOffsForCurrentNotes(); ... releaseArpNote(currentArpNotes_[releasedCount], humanizedSampleOffset,' for all current notes. Measured (D1), chords without a common pitch, 1/16: gate 150 % wants 9000 samples, gate 200 % wants 12000, both give 6000. Single notes reach their length within 2 samples.

**Suggested fix.** arpeggiator_core.cpp, fireStep, result.count > 1 branch: release only the current notes that are in the new chord or that have no pending NoteOff (they were held for a tie or slide); leave the others tracked with their pending NoteOff. Use cancelPendingNoteOffsFor(note) and removeFromCurrentArpNotes(note) as the single-note path does. Ruinae shares this path: its chord presets with a gate above 100 % change.

**Failing test.** TEST_CASE("ArpeggiatorCore: chord lane keeps a gate above 100 %", "[processors][arpeggiator_core][chord][gate]") in dsp/tests/unit/processors/arpeggiator_core_scalechord_test.cpp: held 48, 61 and 74, chord lane Triad, gate 150 %, step 6000 samples: every note lasts 9000 samples within 2, NoteOns and NoteOffs balance. Section: one held key (the same chord again): each note ends at the next strike, NoteOff first.

**Verification.** Round 1, plausible: The chord branch cancels every pending NoteOff and releases every current note (arpeggiator_core.cpp:1255-1275), so different-pitch chords cannot overlap at gate above 100 %; audit_accuracy-D1-gate.csv reads 6000 samples where 9000/12000 are wanted. The intent is unsettled: the FR-022 comment there and plugins/gradus/CHANGELOG.md:198 describe chords as replacing the previous notes, while the single-note path keeps other pitches overlapping (1310-1330).

#### GRA-041 — Chord notes that clamp to 127 or to the range edge play wrong pitches and strike one pitch several times in one step

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.cpp:960-1067`

**Problem.** Inversion, voicing, pitch offset, transpose and range Clamp each clamp every chord note by itself, and no stage removes a pitch that is in the chord twice.

**Consequence.** A high chord becomes a cluster of identical notes; the first NoteOff ends the pitch for a simple synth, and three voices sound at 127.

**Evidence.** Code: 'std::clamp(raised, 0, 127)' per note and no comparison of result.notes among themselves. Measured (D8), root 115: Major 7th, Spread: want 115 122 131 138, got 115 122 127 127; 3rd inversion: got 126 127 127 127. B4: chord Triad with range 60 to 66 Clamp: 100 of 100 runs strike a sounding pitch.

**Suggested fix.** arpeggiator_core.cpp, fireStep, after the range mapping block and outside its if: when result.count > 1, keep note i only if no kept note has the same number, move its velocity along (keep the higher one) and set result.count. In chord_generator.h, applyInversion and applyVoicing: a note that would pass 127 stays in its octave instead of being clamped.

**Failing test.** TEST_CASE("Arp Chord Lane: a step never sends the same note twice", "[arpeggiatorcore][chord][range]") in dsp/tests/unit/processors/arpeggiator_core_scalechord_test.cpp: held 60, chord lane Triad, range 60 to 66 Clamp: NoteOns 60, 64 and 66 once each; held 115, 7th, Spread: all NoteOns of a step are different and have the pitch classes of the chord.

**Also reported as.** lanes: Two chord notes that land on one MIDI note are sent twice, and the first NoteOff cuts the second strike. Range Clamp or Wrap, and the 0..127 clamps of the chord, inversion, voicing, pitch and transpose stages, can put several chord notes on one pitch. Nothing removes the duplicates, so the step sends several NoteOns and several NoteOffs for the same pitch. Fix proposed there: ArpeggiatorCore::fireStep: after the range-mapping block (outside its if, so the plain 0..127 clamps are covered too), compact result.notes to unique pitches: keep the first occurrence with the larger of the velocities, and move preAccentVelocities along with it. This runs before the humanize, ratchet and strum code, so they see the unique count. The fix reaches Ruinae.; lit-harmony: Chord notes that clamp to the same key are all sent: one step plays the same note up to four times. Range Mode Clamp (the default mode), and the clamp at 127 in chord expansion, pitch lane and transpose, move several notes of a chord onto one key. Nothing removes the duplicates afterwards, so the step sends several NoteOns for the same channel and key with note id -1, and the same number of NoteOffs. Fix proposed there: dsp/include/krate/dsp/processors/arpeggiator_core.cpp, fireStep: after the range mapping block (and outside its if, so that the 127 clamp and doubled chord tones are covered) compact result: keep note i only if no kept note j < i has the same number; move its velocity along, keep the higher velocity of the two; set result.count. Only for result.count > 1.

**Verification.** Round 1, confirmed: Chord expansion, inversion, voicing (chord_generator.h:175-237), pitch, transpose and range Clamp (arpeggiator_core.cpp:1000-1068) clamp each note alone and nothing removes duplicates before the NoteOn loop (1285). It needs chords near 127 or a narrowed range (default 0..127, mode Clamp), so it is an edge case.

#### GRA-042 — The audition clicks at most note starts: a re-struck voice drops to 0 and the 1/N level of the other voices is snapped

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `plugins/gradus/src/dsp/audition_voice.h:57-63`

**Problem.** noteOn sets envLevel_ to 0 while the voice may still sound or release, which is a jump in the output. In processor.cpp:475-478 a new voice snaps the gain of all voices to 1/N at once (polyRamp_.snapTo), which makes the sounding ones jump as well.

**Consequence.** Clicks in the audition synth, already at the default 80 % gate with one key, and with strummed chords or a gate of 99 % and more at nearly full level.

**Evidence.** Code: 'envPhase_ = EnvPhase::Attack; envLevel_ = 0.0f;' and 'if (target < polyRamp_.getCurrentValue()) { polyRamp_.snapTo(target);'. Measured (F2), sine, 1/16, second difference at the note-on: one key, gate 80 % (default) -17.5 dBFS; gate 99 % -2.8 dBFS; the same note at 100 % -2.5 dBFS; three keys Up at 150 % -8.4 dBFS; chord strummed over 50 ms -7.2 dBFS; gate 50 % -46.5 dBFS (no jump).

**Suggested fix.** audition_voice.h, noteOn: remove 'envLevel_ = 0.0f;' so that the attack rises from the present level (reset() still sets 0 for a fresh voice). processor.cpp, setPolyTarget: glide down over about 2 ms, the attack time of the new voice, instead of snapTo; the new voice is still quiet then, so the sum stays below full scale.

**Failing test.** TEST_CASE("Audition: note starts do not click", "[processor][gradus][audition]") in plugins/gradus/tests/unit/processor/audition_polyphony_test.cpp: audition on, sine, volume 1; sections one key at gate 80 % and 100 %, and a three-note chord with strum 50 ms: the largest absolute second difference of the output stays below 0.01, and the peak of an 8-note chord stays at or below 1.0.

**Also reported as.** process: The audition clicks when the same pitch is struck again while it still sounds or releases. The voice allocator gives a repeated pitch the same voice, and noteOn() sets envLevel_ to 0 at once although the voice may be at sustain level or in its 30 ms release. The output jumps from its current value to 0 in one sample. Fix proposed there: audition_voice.h, noteOn(): remove `envLevel_ = 0.0f;`, so the attack rises from the current level (the oscillator phase already runs on). reset(), which a hard steal and the activation call, still sets it to 0, so a fresh voice is unchanged.

**Verification.** Round 1, confirmed: noteOn zeroes envLevel_ on a sounding or releasing voice (audition_voice.h:57-63), and setPolyTarget snaps the 1/N gain downward (processor.cpp:475-478); the F2 probe CSV shows -17.5 dBFS at the default gate and -2.5 dBFS at 100 %. The gain snap is a deliberate BR-197 choice to avoid clipping, and the proposed fix is incomplete: a same-note retrigger first emits Steal (voice_allocator.h:845-852), whose voice.reset() (processor.cpp:72) zeroes the level as well.

#### GRA-043 — F14 (incomplete): changes of Speed Curve Depth 3500 to 3507 never reach the engine, only an editor edit or a reload does

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `plugins/gradus/src/processor/processor.cpp:1105-1113`

**Problem.** applyParamsToEngine pushes the depth only for lanes 8 and 9. For lanes 0 to 7 the engine gets it from setState or from the editor's SpeedCurveTable message, so a value that comes in as a parameter change is stored and ignored.

**Consequence.** Host automation and hardware control of eight automatable parameters do nothing until the project is reloaded, and then the sound changes.

**Evidence.** Code: 'Depth is set in setState() on a load and in notify() on an editor edit.' and no setLaneSpeedCurveDepth for lanes 0 to 7. Measured with a curve enabled: 5 values of each of 3500 to 3507 give 1 distinct note list.

**Suggested fix.** processor.cpp, onParam / applyParamsToEngine: call arpCore_.setLaneSpeedCurveDepth(lane, depth atom) for lanes 0 to 7, and let the SpeedCurveTable message store the depth in the same atom first, so that the two writers agree.

**Failing test.** TEST_CASE("Gradus: an automated Speed Curve Depth changes the pattern", "[gradus][processor][speedcurve]") in plugins/gradus/tests/unit/processor/speed_curve_depth_test.cpp: state with an enabled sine curve on the velocity lane, depth 0; a parameter change of 3500 to 1.0 gives the same notes as a state saved with depth 1.0.

**Also reported as.** parameters: Host automation of the eight Speed Curve Depth parameters never reaches the engine. Parameters 3500-3507 are automatable and stored in arpParams_, but applyParamsToEngine never calls setLaneSpeedCurveDepth for lanes 0-7; only setState and the editor SpeedCurveTable message do. Fix proposed there: In Processor::applyParamsToEngine call arpCore_.setLaneSpeedCurveDepth(i, arpParams_.<lane>SpeedCurveDepth.load()) for i = 0..7, and in Processor::notify replace the direct arpCore_ depth write with a store into the matching arpParams_ depth atomic so message and parameter agree.; process: Automating a Speed Curve Depth parameter (3500-3507) does nothing until the state is reloaded. The eight lane depths are registered with kCanAutomate and onParam stores them in arpParams_, but applyParamsToEngine deliberately skips them. The engine depth is written only by setState and by the SpeedCurveTable message, which the editor sends only for the user's own knob edits (`if (!control.isEditing()) return;`). Fix proposed there: processor.cpp: in applyParamsToEngine call arpCore_.setLaneSpeedCurveDepth(i, ...) for lanes 0-7 from arpParams_.velocityLaneSpeedCurveDepth ... inversionLaneSpeedCurveDepth (the order of the depths array in setState). In notify(), where the message's depth is read, also store it into the same arpParams_ atomic, so a host that does not relay the knob's performEdit keeps the value and the next push does not undo it.

**Verification.** Round 1, confirmed: onParam only stores lanes 0-7 depth (arpeggiator_params.h:560-571); applyParamsToEngine pushes depth only for lanes 8 and 9 (processor.cpp:1176, 1237), so lanes 0-7 reach the engine only via setState (processor.cpp:697) or the SpeedCurveTable message (processor.cpp:742). The editor sends that message only for its own edits (controller_verify_view.cpp:970 isEditing guard), so automation has no effect until a reload. It matters only with an enabled curve on that lane.

#### GRA-044 — F14 (incomplete): Speed Curve Depth of the MIDI Delay lane (3706) and the Sequencer Note lane (3810) can never do anything

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `plugins/gradus/src/processor/processor.cpp:1237-1238`

**Problem.** The depth is pushed for lanes 8 and 9, but a curve acts only when its lane is enabled, and nothing enables or fills a curve for these lanes: setState handles lanes 0 to 7 and the message refuses lane 8 and above.

**Consequence.** Two automatable, saved parameters are dead.

**Evidence.** Code: 'arpCore_.setLaneSpeedCurveDepth(9, ...)' against 'for (size_t i = 0; i < 8; ++i) { ... setLaneSpeedCurveEnabled(i, curve.enabled);'. Measured: 3706 and 3810, 5 values each, 1 distinct note list.

**Suggested fix.** Either extend speedCurves, its state block and the SpeedCurveTable message to ten lanes, or register 3706 and 3810 hidden and not automatable and take their knobs out of the editor; keep reading them from old states.

**Failing test.** TEST_CASE("Gradus: every visible Speed Curve Depth can change the notes", "[gradus][processor][speedcurve]") in plugins/gradus/tests/unit/processor/speed_curve_depth_test.cpp: for each depth parameter that is not hidden, an enabled curve with depth 0 and 1 gives different note lists.

**Also reported as.** parameters: Sequencer Note and MIDI Delay speed-curve depth controls are dead. The piano-roll header has a CURVE knob (3810) and parameter 3706 is automatable, but lanes 8 and 9 never get a curve table or enabled flag (only indices 0-7 are set). Fix proposed there: Remove the CURVE label and ArcKnob from editor.uidesc and register 3706 / 3810 with kIsHidden and without kCanAutomate (keep IDs and state fields); adjust flag comparisons in policy tests if any.; process: The CURVE knob of the Sequencer Note lane is dead. The depth of lane 9 is pushed to the engine, but the engine uses it only when that lane's speed curve is enabled, and nothing ever enables it: process() and setState() set the flag for lanes 0 to 7 only and the SpeedCurveTable message refuses lane >= 8. The sequencer page has no curve editor for this lane. Fix proposed there: plugins/gradus/resources/editor.uidesc: remove the CURVE label and the ArcKnob at origin 314, 14 of the Sequencer Note lane header. Keep parameter 3810 registered, so old states and automation still load. (A curve editor for lane 9 would be a new feature.); editor-wiring: Sequencer Note lane CURVE depth knob does nothing. The piano-roll header has a CURVE depth knob (3810). The processor stores the depth for engine lane 9, but no lane 9 speed curve can exist: there is no editor or enable switch for it and notify rejects lane >= 8, so the engine's enabled flag for lane 9 is never true. Fix proposed there: editor.uidesc, PianoRollContent: remove the CURVE label and knob (keep parameter 3810 registered and in the state for compatibility), or give lane 9 a curve editor if the feature is wanted. Keep the Speed, Swing, Jitter and Steps controls of that header.

**Verification.** Round 1, confirmed: Speed curve enabled flags are set only for lanes 0-7 (processor.cpp:251-254, 689-697) and notify rejects lane >= 8 (processor.cpp:730), so the depth pushed for lanes 8 and 9 can never act. Both parameters are registered automatable (arpeggiator_params.h:1291-1294, 1378-1381) and the 3810 knob is visible in the editor (editor.uidesc:719); 3706 has no knob. The code comment at processor.cpp:1173-1175 acknowledges the gap for lane 8 but does not make the dead control intended.

#### GRA-045 — Falling Legato plays only the lowest key of a 4-note chord: its ties sit on the steps that should start the notes

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `tools/gradus_preset_generator.cpp:536-545`

**Problem.** Six of the eight modifier steps carry Tie, which means 'hold the last note and strike nothing', and every tied step uses up an arp note. Only steps 4 and 8 sound. The accents sit on tied steps, so they never sound, and the 'occasional staccato' gates are always suppressed by the tie that follows.

**Consequence.** A preset that should run down the chord in legato repeats one pitch class; its gate lane, gate knob and accents do nothing.

**Evidence.** Code: 'kStepActive | kStepAccent | kStepTie, kStepActive | kStepTie, kStepActive | kStepTie, kStepActive'. Measured with C3 E3 G3 B3 for 16 bars: 32 notes, 3 pitches, all C; gate 11 % and 200 % give an equal list (mean length 976 ms).

**Suggested fix.** gradus_preset_generator.cpp, Falling Legato: mod8 = {Active|Accent, Active, Active|Tie, Active, Active|Accent, Active, Active|Tie, Active}, and move the 0.5 and 0.4 gates to steps that are not followed by a tie (the legato comes from the gates above 100 %); generate the preset again.

**Failing test.** TEST_CASE("Gradus: Falling Legato walks the whole chord", "[gradus][preset]") in plugins/gradus/tests/unit/vst/factory_preset_load_test.cpp: hold 48 52 55 59 for 8 bars: all four pitch classes play, and NoteOns with an accented velocity exist.

**Verification.** Round 1, confirmed: Falling Legato ties steps 1-3 and 5-7 (tools/gradus_preset_generator.cpp:537-542); the selector advances before modifier evaluation (arpeggiator_core.cpp:556) and a Tie returns without a NoteOn (:867-890), so only steps 4 and 8 strike. In Down mode with four held notes those are every fourth arp note, always the same pitch class, and the accents on tied steps never sound; probes/audit_audibility-results.txt:35 reports the same (all C).

#### GRA-046 — Markov never plays held notes that share a scale degree, the eighth and later keys in Chromatic, or the eighth degree of the diminished scales

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** modes | **At:** `dsp/include/krate/dsp/primitives/held_note_buffer.h:664-688`

**Problem.** Each degree keeps only one held note, the lowest. An octave doubling, or an out-of-scale key that noteToScaleDegree rounds to an occupied degree, is dropped. In Chromatic only the first 7 keys get a degree. In the two 8-degree diminished scales degree 7 is rejected.

**Consequence.** Notes the player holds stay silent: with C4 E4 G4 C5 in C major the C5 never sounds, and two Cs an octave apart repeat the lower one for ever. CHANGELOG: 'picks the next held note'.

**Evidence.** `if (heldNotesByDegree[deg] < 0) { heldNotesByDegree[deg] = i; }` (comment: 'First-come wins on conflict'), `const size_t n = std::min<size_t>(size, kMarkovMatrixDim);` and `if (deg >= 0 && std::cmp_less(deg, kMarkovMatrixDim))`. Measured with Uniform over 7000 steps: C major 60 72 gives 7000 / 0; C major 60 64 67 72 gives 2027 / 1970 / 3003 / 0; C major 60 61 gives 7000 / 0; Chromatic with 9 keys gives 0 for the 8th and the 9th; Diminished WH with all 8 degrees gives 0 for the 8th.

**Suggested fix.** held_note_buffer.h, advanceMarkov: give every held note a degree (Chromatic: i % 7; else noteToScaleDegree(...) % 7). After the degree is chosen, count the held notes of that degree; with one, take it as now and draw no extra random number; with more, take number rng_.next() % count among them.

**Failing test.** TEST_CASE("NoteSelector - Markov reaches every held note", "[note_selector_markov]") in dsp/tests/unit/primitives/held_note_buffer_test.cpp: uniform matrix, 7000 steps, for the sets {Major: 60 72}, {Major: 60 64 67 72}, {Major: 60 61}, {Chromatic: 60 62 64 65 67 69 71 72 74}, {DiminishedWH: 60 62 63 65 66 68 69 71}: each held note is played at least 200 times.

**Also reported as.** measured: Markov never plays a held note that shares its scale degree with a lower one, nor the keys from the eighth on. The degree table keeps one held note per degree (first come wins) and only the first seven keys in Chromatic; degrees outside the 7 x 7 matrix are ignored. A drawn degree that is not held goes to the nearest held one, so the top key collects the surplus. Fix proposed there: held_note_buffer.h, NoteSelector::advanceMarkov: give every held note a degree (Chromatic: i % 7, else noteToScaleDegree(...) % 7); after the degree is chosen take a random one of the held notes of that degree (draw only when there is more than one). For a degree with no held note, draw again among the held degrees with the row's weights instead of taking the nearest.

**Verification.** Round 1, confirmed: advanceMarkov keeps one held note per degree, first come wins (held_note_buffer.h:676-684), caps Chromatic at the first 7 keys (:670-673) and ignores degree 7 of the 8-note scales (:679), so those held keys are never picked; Chromatic is the default scale (arpeggiator_params.h:184). The 7x7 degree matrix is intended and documented (CHANGELOG.md:308), but nothing says that held keys may stay silent, and an octave-doubled chord triggers it in common use.

#### GRA-047 — Octave Mode does nothing in Random, Walk, Gravity and Markov: Interleaved plays the same notes as Sequential

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** modes | **At:** `dsp/include/krate/dsp/primitives/held_note_buffer.h:562-607, 633-644, 757-770`

**Problem.** Both branches of advanceRandom, advanceWalk, advanceGravity and advanceMarkovOctave do the same: step octaveOffset_ by one and choose a new note on every call. Interleaved is defined as 'Each note at all octave transpositions before next note'.

**Consequence.** The Octave Mode control is dead in 4 of the 12 modes, and Interleaved does not do what it is defined to do.

**Evidence.** Random, Sequential branch: `advanceOctaveSequentialAscending();`; Interleaved branch: `++octaveOffset_; if (octaveOffset_ >= octaveRange_) { octaveOffset_ = 0; }`, which is the same operation. Measured, keys 60 64 67, range 3, seed 42, Random: both modes give 60 76 84 67 72 84 60 76 88 67 76 88. Walk, Gravity and Markov are also identical over 20 steps. The specification of the selector, FR-023, asks for every octave of a note before the next one.

**Suggested fix.** held_note_buffer.h: in Interleaved with octaveRange_ > 1, choose a new note only when octaveOffset_ == 0; on the other calls repeat the last chosen note at the next octave. Keep the last choice as a pitch (new member `int lastPickedNote_{-1}`, cleared in reset()) and look it up in `pitched`; if it is no longer held, set octaveOffset_ = 0 and choose a new note. Leave Sequential as it is.

**Failing test.** TEST_CASE("NoteSelector - Interleaved repeats each random pick at every octave", "[note_selector_octave]") in dsp/tests/unit/primitives/held_note_buffer_test.cpp: for Random, Walk, Gravity and Markov (uniform matrix, Chromatic), keys 60 64 67, range 3, Interleaved, 30 steps: notes 3k+1 and 3k+2 equal note 3k plus 12 and plus 24.

**Verification.** Round 1, confirmed: In advanceRandom, advanceWalk and advanceMarkovOctave both branches increment and wrap octaveOffset_ identically (held_note_buffer.h:565-579, 592-606, 761-770), and advanceGravity likewise (:636-643), so Octave Mode has no effect in these four modes. FR-023 of specs/_archive2_/069-held-note-buffer/spec.md:182 requires Interleaved to play each note at all octaves before the next, and that spec covers Random and Walk; only a code comment speaks of per-call rotation, and it does not rule the control dead.

#### GRA-048 — Retrigger Beat misses a bar line that passes while no key is held

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** modes | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.cpp:146-158`

**Problem.** In Live mode with no held key processBlock returns before the bar line is looked for. A bar line in that gap resets neither the selector nor the lanes, which keep the position of the last release.

**Consequence.** A player who lifts the hands between chords and comes in a few milliseconds after the downbeat gets a pattern and ten lanes that start in the middle and stay out of line with the bar until the next one. The same chord played on or before the line starts at step 1.

**Evidence.** `if (heldNotes_.empty() && sourceMode_ != SourceMode::Sequencer) { ... idle_ = true; ... return eventCount; }` stands before `if (retriggerMode_ == ArpRetriggerMode::Beat) { barBoundaryOffset = detectBarBoundary(ctx); }`. Measured at 120 BPM, 1/8 steps, keys 60 64 67 71 74 released at quarter 3.5 and pressed again at 4.02: the first notes of the bar are 67 71 74 60 64 (4.5 to 6.5); held over the line the bar starts with 60.

**Suggested fix.** arpeggiator_core.cpp, ArpeggiatorCore::processBlock: in the empty-buffer branch, after emitPanicNoteOffs and before the return, add `if (retriggerMode_ == ArpRetriggerMode::Beat && detectBarBoundary(ctx) != SIZE_MAX) { selector_.reset(); swingStepCounter_ = 0; resetLanes(); }`. Nothing sounds there, so no NoteOff is needed. Do not touch the step clock.

**Failing test.** TEST_CASE("ArpeggiatorCore: Retrigger Beat -- a bar line without held keys still restarts the pattern", "[processors][arpeggiator_core]") in dsp/tests/unit/processors/arpeggiator_core_core_test.cpp: 48 kHz, 120 BPM, 4/4, 1/8 steps, Up, Retrigger Beat, blocks of 480 samples with syncToMusicalPosition and projectTimeMusic. Hold 60 64 67 71 74 from quarter 0, release at 3.5, press again at 4.02. Assert that the first NoteOn after 4.02 is 60 and the next ones 64, 67. Also put a velocity lane of length 3 on the arp and assert that the first note of the bar uses its step 0.

**Verification.** Round 1, confirmed: The empty-buffer branch returns (arpeggiator_core.cpp:146-158) before detectBarBoundary (175), and in Beat mode noteOn resets nothing (arpeggiator_core.h noteOn resets only for Note mode), so a bar line passed with no key held leaves selector and lanes mid-pattern. This contradicts FR-023 of specs/_archive2_/070-arpeggiator-core/spec.md, which requires the reset at bar boundaries.

#### GRA-049 — Notes latched in Live keep transposing the Sequencer pattern when no key is held

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** modes | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.h:712`

**Problem.** setSourceMode stores the mode only. Notes that Latch Hold or Add kept after their keys went up stay in heldNotes_, and fireStep takes the last of them as the transposition root in Sequencer mode, where Latch must be inert. Their NoteOff has already been used up under Latch.

**Consequence.** Latch a chord, let go, switch Source to Sequencer: the pattern plays transposed and with the velocity of the latched key although nothing is held. Playing and releasing another key goes back to the latched root. It ends at the next transport start, or when the latched key itself is pressed and released. CHANGELOG: 'no held notes = no transposition'.

**Evidence.** `void setSourceMode(SourceMode mode) noexcept { sourceMode_ = mode; }` and, in fireStep, `if (!held.empty()) { heldRoot = static_cast<int>(held.back().note); ...}`. Measured: key 72 latched and released in Live, then Sequencer with all pitches at 60: output 72 72 72 72, and again 72 after key 65 was pressed and released; expected 60.

**Suggested fix.** arpeggiator_core.h, setSourceMode: when the mode changes to Sequencer, remove from heldNotes_ every note whose key is not physically down and set latchActive_ = false. Use the pressed-key table that the correction of Ruinae RUI-001 / RUI-005 adds (task T1.1 there); without it, keep a 128-entry table set in noteOn and cleared in noteOff and reset(). Do nothing when the mode is unchanged, since the processor calls the setter on every block. Keys that are still down stay, as the function comment says.

**Failing test.** TEST_CASE("Seq transpose: notes latched in Live do not transpose the sequencer", "[gradus][source_mode][transpose]") in plugins/gradus/tests/unit/processor/source_mode_transpose_test.cpp: ArpeggiatorCore in Live with Latch Hold, noteOn(72), noteOff(72), setSourceMode(Sequencer), all steps at 60 and not rests: every NoteOn is 60. Repeat with Latch Add. Section 2: key 72 still down at the switch: NoteOns are 72 until its release, then 60.

**Also reported as.** sequencer: Notes latched in Live keep transposing the Sequencer pattern after the switch (spec 142 FR-022). The Sequencer root is heldNotes_.byInsertOrder().back(), and heldNotes_ still holds the notes Latch Hold or Add keeps in Live. No key is down, so no NoteOff ever removes them. FR-022 says Latch is ignored in Sequencer mode and the root reverts when the last key is released. The existing latch test presses and releases its key in Sequencer mode only. Fix proposed there: arpeggiator_core.h: add a second `HeldNoteBuffer physicalKeys_` that holds the raw keys that are down: noteOn(note, velocity) in noteOn(), noteOff(note) in noteOff(), in both source modes and for every latch mode, clear() in reset(). fireStep's seqMode branch reads root and velocity from physicalKeys_ instead of heldNotes_. Live keeps its latched notes for the way back. Using raw keys also keeps Scale Quantize Input out of the root.

**Verification.** Round 1, confirmed: setSourceMode only stores the mode (arpeggiator_core.h:712) and the switch path only panics the sounding notes (processor.cpp:1194-1201), so latched entries stay in heldNotes_. The Sequencer branch of fireStep takes root and velocity from heldNotes_.byInsertOrder().back() (arpeggiator_core.cpp, seqMode block), contrary to spec 142 FR-022 that Latch is inert there. It needs the switch during playback, since a later transport start resets the core (processor.cpp:359-362).

#### GRA-050 — Chord-mode presets program chord, inversion and voicing lanes that the engine ignores

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** parameters | **At:** `tools/gradus_preset_generator.cpp:2154-2181`

**Problem.** Euclidean Chord Maze and Guitar Strum Groove use ArpMode Chord and set chord, inversion and Spread voicing; fireStep skips chord expansion, inversion and voicing in Chord mode.

**Consequence.** The programmed chord progression and voice leading never sound; these presets play only the held notes.

**Evidence.** arpeggiator_core.cpp:960-962 "if (chordType != ChordType::None && arpMode_ != ArpMode::Chord && result.count == 1)"; both decoded presets have mode=9 with non-zero chord lanes.

**Suggested fix.** In tools/gradus_preset_generator.cpp change both presets from kModeChord to a single-note mode (kModeUp) so the chord lane applies, then regenerate.

**Failing test.** TEST_CASE "Gradus factory presets: a programmed chord lane is reachable" in plugins/gradus/tests/unit/parameters/factory_preset_data_test.cpp: for each preset with a non-zero chord step inside chordLaneLength, assert mode != 9.

**Also reported as.** measured: Euclidean Chord Maze has no chord progression: mode Chord switches its chord, inversion and voicing lanes off. The preset sets mode Chord and also programs an 8-step chord lane, an inversion lane and Spread voicing. fireStep skips the chord lane in mode Chord, so the three do nothing. Fix proposed there: gradus_preset_generator.cpp, Euclidean Chord Maze: use kModeUp (or AsPlayed) so that the chord lane builds the chords; generate the preset again.

**Verification.** Round 1, confirmed: Euclidean Chord Maze and Guitar Strum Groove set kModeChord with chord, inversion and Spread voicing (tools/gradus_preset_generator.cpp:2157-2178, 2315-2330). arpeggiator_core.cpp:960-980 applies chord expansion, inversion and voicing only when arpMode_ != Chord, so none of the three does anything; the engine skip is deliberate and commented, so the defect is in the presets.

#### GRA-052 — F18 incomplete: a block in which the last audition voice ends is flagged silent although it carries audio

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** process | **At:** `plugins/gradus/src/processor/processor.cpp:614-617`

**Problem.** silenceFlags is set from whether a voice is active at the END of the slice, and each slice overwrites the flag of the slices before it. When the last release ends inside the block, or an earlier slice of the block had sound and the last one has none, the flag says silent for a buffer with signal.

**Consequence.** A host that honours the flag drops the whole block, so the end of a note is cut off with a click. It happens at every note that is followed by a gap, and more is lost the larger the block.

**Evidence.** `data.outputs[0].silenceFlags = (auditionOn && anyAuditionVoiceActive()) ? 0 : 0x3;`. Measured with one held key, default pattern, 2 s: 8 of 172 blocks of 512 are flagged silent with a peak of 0.162, 8 of 86 blocks of 1024 with a peak of 0.354, 4 of 43 blocks of 2048 with a peak of 0.497.

**Suggested fix.** processor.cpp: remove the silenceFlags assignment from render() (614-617). In process(), after slicer_->run(), when data.numSamples > 0 and resolveMainOut(data) is valid, call the shared Krate::Plugins::writeSilenceFlags(data.outputs[0], out.left, out.right, numSamples) (process_bus.h), which tests the written samples of the whole call.

**Failing test.** TEST_CASE("silenceFlags is never set for a block with audition signal", "[processor][gradus][audition]") in plugins/gradus/tests/unit/processor/audition_and_tempo_test.cpp: audition on, one held key, block sizes 512 and 2048, 2 s; for every block assert that silenceFlags == 0x3 exactly when all samples are 0.

**Verification.** Round 1, confirmed: render() sets silenceFlags from whether a voice is still active after the slice and overwrites it on every slice (processor.cpp:604-617), with no later correction in process(). A block in which the last release ends, or whose earlier slice had sound, is therefore flagged silent although it holds audio. The effect is limited to the audition monitor in hosts that honour the flag.

#### GRA-053 — Every lane playhead shows the next step, not the step that sounds

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** process | **At:** `plugins/gradus/src/processor/processor.cpp:272-286`

**Problem.** The playhead parameters send lane.currentStep(). fireStep reads the step and then advances the lane in the same sample, so for the whole duration of a step currentStep() is the position of the following one. The editor draws that number as the playing step without a correction.

**Consequence.** The highlighted cell in the lanes and in the ring is one step ahead of what is heard, so a user who wants to correct a wrong note edits the wrong cell.

**Evidence.** `{kArpPitchPlayheadId, arpCore_.pitchLane().currentStep()}`, and arpeggiator_core.cpp:686-699 advances every lane inside fireStep. Measured on a 4-step pitch lane: sounding step 0 gives playhead 1, 1 gives 2, 2 gives 3, 3 gives 0.

**Suggested fix.** arpeggiator_core: keep `std::array<uint8_t, kNumLanes> firedLaneSteps_{}`, filled in fireStep before the lanes advance (firedLaneSteps already holds lanes 0-7; add midiDelayLane_ at 8 and, in Sequencer mode, seqNoteLane_ at 9), set to 0 in resetLanes(), with a getter firedLaneStep(lane). In processor.cpp process() build the playheads array from arpCore_.firedLaneStep(0..9) in place of currentStep(). Ruinae (processor.cpp:570-577) has the same lines.

**Failing test.** TEST_CASE("The playhead parameter names the step that sounds", "[processor][gradus][playhead]") in a new file plugins/gradus/tests/unit/processor/playhead_step_test.cpp: a 4-step pitch lane 0, 1, 2, 3, key 60, outputParameterChanges connected; after every block with a NoteOn assert round(kArpPitchPlayheadId value * 32) == pitch - 60.

**Verification.** Round 1, confirmed: process() publishes lane.currentStep() (processor.cpp:272-286), and fireStep reads the step (arpeggiator_core.cpp:576-591) then advances every lane in the same call (arpeggiator_core.cpp:686-699; ArpLane::advance increments position_). The controller passes value*32 to the views unchanged (controller_view_sync.cpp:360-369), so at 1x speed the highlighted cell is the next step. It is a display-only error; lanes slower than 1x are off only on some steps.

#### GRA-054 — Retrigger Beat puts the bar lines in the wrong place after a time signature change

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** sequencer | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.h:1308-1318`

**Problem.** detectBarBoundary computes bar lines as multiples of the current bar length from ppq 0. That holds only when the whole song has one meter. The host gives the true bar start in ProcessContext::barPositionMusic (kBarPositionValid); nothing in Gradus or the shared HostTransport reads it.

**Consequence.** In a song that changes meter, every later Retrigger Beat restart can fall in the middle of a bar, for the rest of that section.

**Evidence.** `samplesToNextBoundary(ctx.projectTimeMusic, quartersPerBar, ...)`, whose boundaries are k x quartersPerUnit from ppq 0. Measured with the real Processor: one bar of 4/4, then 3/4 (bars at 4, 7, 10, 13): the pattern restarts at 6, 9, 12, 15. A grep for barPositionMusic in plugins/gradus, plugins/shared/src and dsp/include finds nothing.

**Suggested fix.** Add `double barPositionMusic = 0.0; bool barPositionMusicValid = false;` to BlockContext (dsp/include/krate/dsp/core/block_context.h). HostTransport::begin (plugins/shared/src/processor/host_transport.h) fills them when kBarPositionValid is set, the value is finite and the position is valid. detectBarBoundary, when barPositionMusicValid, takes the edges llround((barPositionMusic + k x quartersPerBar) x 60 / tempo x fs), k = 0, 1, ..., minus ppqToSamples(projectTimeMusic), and returns the first one >= 0. Without the flag it stays as it is. Shared with Ruinae.

**Failing test.** TEST_CASE "Retrigger Beat follows the host's bar position after a meter change" in plugins/gradus/tests/unit/processor/retrigger_beat_and_echo_step_test.cpp: Sequencer, 1/8, 16 steps 60..75, one bar of 4/4 then 3/4 with barPositionMusic 4, 7, 10 and kBarPositionValid. Assert pitch 60 at ppq 4, 7, 10 and 13. Today it is at 6, 9 and 12.

**Verification.** Round 1, confirmed: detectBarBoundary passes only ppq and the current bar length to samplesToNextBoundary (arpeggiator_core.h:1308-1318), so bar lines are multiples of the current bar from ppq 0. A grep of plugins/gradus, plugins/shared/src and dsp/include finds no barPositionMusic or kBarPositionValid, so after a meter change not aligned to that grid Retrigger Beat restarts mid-bar.

#### GRA-056 — Moving Swing while playing drops or doubles a step and leaves the pattern displaced

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** sequencer | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.h:1262-1302`

**Problem.** syncSwingPair rebuilds the swung grid with the current swing at every slice. When Swing falls below the point already reached in the long half, the short step's onset lies in the past and is never fired. When it rises after the short step has fired, the same onset comes again. Only swingStepCounter_ is corrected, not the note selector or the lanes.

**Consequence.** Turning or automating Swing during host-synced playback gives a missing or an extra note, and from then on the pattern is one step late or early against the bar until the next restart.

**Evidence.** Measured with the real Processor, 1/8, 16 steps, pitch = 60 + step. Swing 75 to 0 % at ppq 4.7: 68@4.0 69@5.0, nothing at 4.5, pitch 72 at 6.5 (should be 73). Swing 0 to 75 % at 4.6: 69@4.5 70@4.875 71@5.0 (should be 70). Code: `stepClock_ = grid; ... ++swingStepCounter_;`.

**Suggested fix.** arpeggiator_core.{h,cpp}: add `float appliedSwing_`, used instead of swing_ in exactStepSamplesFor, applyHostSync and syncSwingPair. Take over swing_ only in beginStepAtEdge when a pair starts (swingStepCounter_ even; when appliedSwing_ is 0 and the call is host-synced, set the parity from stepClock_.stepIndex() first), and in restartStepClock and reset(). Pair starts do not depend on swing, so no onset can be passed or repeated.

**Failing test.** TEST_CASE "ArpeggiatorCore: a swing change inside a pair neither drops nor repeats a step" in dsp/tests/unit/processors/arpeggiator_core_step_clock_test.cpp: tempo-synced 1/8 with syncToMusicalPosition, 8 held notes AsPlayed; change swing 75 to 0 at ppq 4.7 and, in a second section, 0 to 75 at 4.6. Assert exactly 2 NoteOns per beat and the note at every whole beat b equal to held note (2b mod 8). Today it is one step off after the change.

**Verification.** Round 1, confirmed: syncSwingPair rebuilds the grid from the current swing and replaces the running clock, correcting only swingStepCounter_ (arpeggiator_core.h:1262-1302), so a short onset moved later after it fired is fired again. At swing 0 applyHostSync uses syncToPpq instead (arpeggiator_core.h:1243-1255), and an onset now in the past is not fired. Lanes and selector advance per fired step, so the pattern stays one step displaced until a restart; swing is pushed live (processor.cpp:973).

#### GRA-F101 — 19 factory presets write the pitch lane in semitones, but the engine plays it as scale degrees: octave jumps move 1.5 to 2.4 octaves and scale walks skip notes

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** followup-1 | **At:** `tools/gradus_preset_generator.cpp:679-683`

**Problem.** With any scale but Chromatic, ArpeggiatorCore::fireStep passes each pitch step to ScaleHarmonizer::calculate as scale degrees (arpeggiator_core.cpp:984-996). The generator's arrays are semitones. 27 presets set a scale other than Chromatic and call setPitchLane. In 19 of them the values are plain errors, in 8 they are a matter of taste.

PLAIN ERRORS, octave steps (+-12 is an octave only in Chromatic; an octave is 5 degrees in a pentatonic scale, 6 in Blues and Whole Tone, 7 in a seven-note scale, 8 in the diminished scales). Played interval in semitones, from the scale root:
- Acid Bass 303 (line 683, minor pentatonic, 'bass movement with octave jumps'): -12 plays -29, 3 plays 7, 5 plays 12, 7 plays 17.
- Acid Stab (724, Blues, 'octave jumps for aggression'): +-12 plays +-24.
- Acid Bubbles (807, Blues): +-12 plays +-24, 7 plays 15, 10 plays 19.
- Acid Hypnotic (851, minor pentatonic, 'repetitive octave root movement'): -12 plays -29, 12 plays 29, so another pitch class.
- 5x11 Hypnosis (1120, Dorian): 12 plays 21, 10 plays 17, 7 plays 12.
- Chaos Garden (1346, Whole Tone): every interval is doubled, +-12 plays +-24.
- Cosmic Entropy (1478, diminished W-H): 24 plays 36, 15 plays 23, +-12 plays +-18.
- Build and Drop (1715, minor pentatonic, 'fills ascending'): 12 plays 29, 7 plays 17, 5 plays 12.
- Chaos Matrix (2064, diminished H-W): 12 plays 18.
- Evolving Haze (2430): 12 plays 21, 7 plays 12.
- Bass Register Lock (2517): 12 plays 21, -12 plays -20, 7 plays 12.

PLAIN ERRORS, walks that spell the scale or its chord in semitones:
- Acid Slide Machine (761, 'minor pentatonic walk' 0 3 5 7 10): plays 0 7 12 17 24, a two-octave leap pattern.
- Prime Cascade 3x7x11 (1242, 'harmonic minor exploration' 0 3 5 7 8 11 12): plays 0 5 8 12 14 19 20.
- Spice Evolver (1296, 'pentatonic intervals' 0 2 4 7 9): plays 0 4 9 16 21.
- Random Walk Drift (1379, 'lydian intervals' 0 4 7 11): plays 0 7 12 19.
- Probability Machine (1429, 'melodic minor intervals' 0 2 3 7 9 11): plays 0 3 5 12 15 19.
- Polyrhythmic Cathedral (2017, harmonic minor, 0 3 7 8 -4 11 12): plays 0 5 12 14 -7 19 20.
- Metamorphosis (2117, melodic minor, 0 3 7 11 = the minor-major 7th chord; the comment does not name it): plays 0 5 12 19.
- Kitchen Sink (2238, 'Phrygian intervals' 0 1 3 5 7 8 10 12): plays 0 1 5 8 12 13 17 20.

TASTE, leave as they are (small steps that are musical as degrees; 7 becomes an octave): Bossa Nova E(5,16) (929), Sparse Pulse E(3,16,5) (1009), 3x5x7 Evolving (1085), 7x13 Phase Drift (1156), 4x5x6 Groove (1203), Chord Cascade (1855), Polymetric Pulse (2386), Polymetric Drift (2751).

**Consequence.** All five Acid presets and 14 others play other notes than they were written for. With the chord C3 E3 G3 B3 held, Acid Bass 303 goes down to MIDI 19 (24.5 Hz) and Acid Hypnotic jumps from Bb3 to F1 and D6 instead of Bb2 and Bb4. A walk through the scale becomes a series of leaps. High notes also clamp out of the scale: Cosmic Entropy ends on MIDI 127 (G), which its Eb diminished scale does not contain. Acid Bass 303 clamps at 0 for a C1 key.

**Evidence.** arpeggiator_core.cpp:984-988 'if (scaleHarmonizer_.getScale() != ScaleType::Chromatic && pitchOffset != 0) { // Scale mode: interpret pitchOffset as scale degrees'. Generator line 851 area: '// Pitch: repetitive octave root movement' / '{0, 0, 0, -12, 0, 0, 0, 12}' with scaleType 11. Ranges in audit_audibility-presets.csv (C3 E3 G3 B3 held): Acid_Hypnotic 29 to 86, pitch classes 0 2 5 (29 = 58 - 29, 86 = 58 + 28); Acid_Bass_303 19 to 72 (19 = 48 - 29); Acid_Slide_Machine 48 to 76; Chaos_Garden 24 to 106; Random_Walk_Drift 52 to 113; Cosmic_Entropy 41 to 127 with pitch class 7; Polyrhythmic_Cathedral 52 to 127 (this 127 is in its scale, so a clamp is likely but not proven). The played intervals were computed with the scale table and the degree arithmetic of scale_harmonizer.h:100-130 and 297-317.

**Suggested fix.** tools/gradus_preset_generator.cpp: change only the array values of the 19 presets to scale degrees, fix their comments to say 'scale degrees', then build the target generate_gradus_presets and commit the regenerated .vstpreset files. Do not change the engine: degrees are the specified meaning. New arrays:
- Acid Bass 303 {0,0,1,0,-5,0,2,0,0,1,0,3,-5,0,0,2}
- Acid Stab {0,6,0,-6,0,6,0,0}
- Acid Slide Machine {0,1,2,3,4,3,2,1}
- Acid Bubbles {0,4,-2,1,6,-1,2,0,4,-4,1,5,-2,0,6,-6}
- Acid Hypnotic {0,0,0,-5,0,0,0,5}
- 5x11 Hypnosis {0,1,3,4,2,-1,0,3,4,6,7}
- Prime Cascade {0,2,3,4,5,6,7,5,4,3,2}
- Spice Evolver {0,1,2,3,4}
- Chaos Garden {0,3,-3,6,-6,2,4,-2}
- Random Walk Drift {0,2,4,6,4,2,1}
- Probability Machine {0,1,2,4,5,6,4,2}
- Cosmic Entropy {0,-8,4,10,-5,2,8,-4,6,-7,16}
- Build and Drop {0,1,2,3,0,2,3,5}
- Polyrhythmic Cathedral {0,2,4,5,0,-2,2,4,6,7,5,2,0}
- Chaos Matrix {0,-4,2,6,-2,4,-6,8,-8,1,3}
- Metamorphosis {0,2,4,6,-1}
- Kitchen Sink {0,1,2,3,4,5,6,7,5,3,1}
- Evolving Haze {0,0,3,4,7,4,3,0,-3,0,3,0}
- Bass Register Lock {0,7,0,4,0,7,-7,4,0,7,0,4,-3,7,0,4}
The last two assume that GRA-038 is fixed (Mixolydian and Phrygian as intended). Intervals that are not in the scale were rounded to the nearest degree.

**Failing test.** TEST_CASE("Gradus factory presets: pitch lanes written for a scale hold scale degrees", "[gradus][vst][preset]") in plugins/gradus/tests/unit/vst/factory_preset_load_test.cpp. Restore each of the 19 presets into a Controller with PresetFile::restoreComponentState, read the pitch lane length and steps with getParamNormalized (step = round(norm * 48) - 24), and compare them with the arrays above. Second assertion, behaviour: load Acid Hypnotic into a Processor at 120 BPM, hold only G3 (55) for 2 bars, collect the note-on pitches and require every one to be 43, 55 or 67. Today the set is 26, 55 and 84.

**Verification.** Round 1, confirmed: arpeggiator_core.cpp:983-992 passes every non-zero pitch step to ScaleHarmonizer::calculate as degrees unless the scale is Chromatic, and setPitchLane (tools/gradus_preset_generator.cpp:152-157) stores the arrays unconverted; I recomputed the listed intervals from the tables in scale_harmonizer.h and they agree (minor pentatonic -12 plays -29, 12 plays 29, 7 plays 17). The probe agrees: Acid_Hypnotic spans 29 to 86 and Acid_Bass_303 19 to 72 in specs/gradus-audit/probes/audit_audibility-presets.csv. Degrees are the specified meaning (specs/_archive2_/084-arp-scale-mode/spec.md FR-005, older than the presets), so the engine is right and the preset data is wrong; no ruling or changelog line makes the values intended. The intent is explicit where a comment names it (683 and 724 octave jumps, 761 'minor pentatonic walk' 0 3 5 7 10, 851 octave root movement, 1242, 1296, 1379, 1429, 2238), but for 5x11 Hypnosis, Chaos Garden, Cosmic Entropy, Chaos Matrix, Build and Drop, Polyrhythmic Cathedral, Metamorphosis, Evolving Haze and Bass Register Lock it is inferred from the numbers alone, so 19 is an upper count. Medium, not high: the notes stay in the scale apart from clamps at 0 and 127, the lane editor labels these steps 'deg' (plugins/shared/src/ui/arp_lane_editor.h:382) and the plugin plays what it shows, and the damage is up to 19 of 60 factory presets leaping about 1.5 to 2.4 octaves where one was meant.

#### GRA-F201 — The AUv3 build sends no MIDI at all: the SDK wrapper never reads the processor's output event list

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** followup-2 | **At:** `extern/vst3sdk/public.sdk/source/vst/auv3wrapper/Shared/AUv3Wrapper.mm:930-932`

**Problem.** AUv3Wrapper.mm hands the processor an EventList for its output events and then ignores it. The only three lines that name outputEvents are its declaration (861), setMaxSize(128) (930) and the assignment to processData (932). internalRenderBlock (2333-2475) calls audioProcessor->process(), forwards the output parameters and clears inputEvents, but it never reads, sends or clears outputEvents. midiOutCount is set at 1233 and never read. The wrapper neither overrides MIDIOutputNames nor calls MIDIOutputEventBlock, so a host does not even see a MIDI output. After 128 events the list is full for good and refuses every further event.

**Consequence.** Gradus AUv3.app is built and staged for the release (.github/workflows/release.yml:320-323), and MANUAL.md:406 offers 'Audio Unit v2/v3' while docs/index.html:45 and :129 offer 'VST3 + Audio Unit' with MIDI output. An AUv3 user can never drive another instrument with it. The audition synth is off by default (processor.h:172), so the plugin is silent until the user turns that on, and then the audition is all there is. Ruinae declares a MIDI output too (ruinae processor.cpp:115) and has the same gap in its AUv3 build. This is not the Ableton Live limit of CHANGELOG.md:277: here no host gets the notes.

**Evidence.** grep -nE 'outputEvents|midiOutCount|MIDIOutputEventBlock|MIDIOutputNames' AUv3Wrapper.mm gives only: 861 `EventList outputEvents;`, 883 `int32 midiOutCount; // currently only 0 or 1 supported`, 930 `outputEvents.setMaxSize (128);`, 932 `processData.outputEvents = &outputEvents;`, 1233 `midiOutCount = component->getBusCount (kEvent, kOutput);`. After process() the render block holds only `outputParamTransfer.transferChangesFrom (outputParamChanges); outputParamChanges.clearQueue (); inputEvents.clear ();`. Found by reading the source; not run on a Mac.

**Suggested fix.** Patch the wrapper at configure time and leave the submodule untouched, as cmake/KrateVstguiPatch.cmake does for VSTGUI. Add cmake/KrateAuv3WrapperPatch.cmake, included in the root CMakeLists.txt right after add_subdirectory(.../auv3wrapper) inside the `if(SMTG_MAC AND XCODE AND SMTG_ENABLE_AUV3_BUILDS)` block. It compiles a corrected copy of AUv3Wrapper.mm in target auv3_wrapper_macos, with the original set to HEADER_FILE_ONLY and its directory as an include directory, and it fails configure unless each text to replace occurs exactly once. Changes in the copy: (1) next to `int32 midiOutCount;` add the ivar `AUMIDIOutputEventBlock midiOutputBlock;`; (2) add the override `- (NSArray<NSString*>*)MIDIOutputNames { return midiOutCount > 0 ? @[ @"MIDI Out" ] : @[]; }`; (3) in allocateRenderResourcesAndReturnError, after the super call succeeds, set `midiOutputBlock = self.MIDIOutputEventBlock;`, and set it to nil in deallocateRenderResources; (4) in internalRenderBlock, directly after `audioProcessor->process (processData);`, loop over outputEvents.getEventCount(). For kNoteOnEvent / kNoteOffEvent build the 3 bytes {0x90 or 0x80 | (channel & 0x0F), pitch & 0x7F, midi7BitFromNormalized (velocity)} as auwrapper.mm:1603-1625 does, and call `midiOutputBlock ((AUEventSampleTime)timestamp->mSampleTime + e.sampleOffset, 0, 3, bytes)` when the block is not nil. Then always call `outputEvents.clear ();`; (5) setMaxSize (2048) for outputEvents. Confirm in a Mac AUv3 host that shows plugin MIDI outputs. If the patch is not wanted, state in MANUAL.md (System Requirements and MIDI Output) and docs/index.html that the AUv3 build has no MIDI output.

**Failing test.** The wrapper builds only with Xcode, so there are two checks. (1) A Node check tools/check-auv3-midi-output.js with a --self-test, run in the macOS CI leg after configure: it reads the AUv3Wrapper.mm that target auv3_wrapper_macos really compiles (the patched copy in the build directory, else the SDK original) and asserts that it contains a MIDIOutputNames override, a call of the MIDI output block after `audioProcessor->process (processData)`, and `outputEvents.clear ()` after that call. It fails on today's file. (2) TEST_CASE("AUv3: a held note reaches the host's MIDI output block", "[gradus][auv3]") in a new macOS-only Objective-C++ file plugins/gradus/tests/unit/vst/auv3_midi_output_test.mm linked to auv3_wrapper_macos: create the AUAudioUnit in process, set MIDIOutputEventBlock to a block that records the bytes, allocate the render resources, schedule a NoteOn 60, render 1 s in blocks of 512, assert that MIDIOutputNames.count == 1 and that at least one 0x90 and one 0x80 message for pitch 60 arrived.

**Verification.** Round 1, confirmed: Traced in the pinned, unmodified SDK (v3.8.1_build_84): AUv3Wrapper.mm:930-932 hands process() an EventList of 128 events, and internalRenderBlock (2333-2475) afterwards transfers only the output parameters and clears only inputEvents; outputEvents is never read or cleared, midiOutCount (1233) is never used, and MIDIOutputNames / MIDIOutputEventBlock occur nowhere in the wrapper, in cmake/ or in plugins/shared/resources/auv3. The AUv2 wrapper does forward the same events (auwrapper.mm:1586-1631), so this is a gap of the AUv3 build only, and no project patch closes it (CMakeLists.txt:317-329 and 426-437 only set the architecture and warning flags). The app is staged for release (release.yml:320-323) and MANUAL.md:406 lists 'Audio Unit v2/v3'; CHANGELOG.md:277 records a limit of Ableton Live, not this one, so it is not a documented decision. Medium rather than high: the loss is total but confined to the AUv3 format, the same installer also installs the VST3 and the AUv2, which both send the notes, and the audition synth still works once enabled (off by default, processor.h:172). Not settled without a Mac: the AUv2 and the AUv3 share the component id aumu/Grad/KrAt (au-info.plist:32-39, audiounitconfig.h:8-16), so if a host lists only the AUv3 of the two, ordinary AU users are hit as well and high would be right.

#### GRA-F202 — NoteOffs that the host's event list refuses are lost: dense patterns leave hanging notes in the AUv2 build at 4096-sample buffers

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** followup-2 | **At:** `plugins/gradus/src/processor/processor.cpp:567-576`

**Problem.** Processor::render ignores the result of data.outputEvents->addEvent(). The SDK's EventList returns kResultFalse when it is full, and the AUv2 wrapper gives it room for 128 events per render call (auwrapper.mm:493). render() sends one batch of up to 128 events per piece, and several pieces per call, so one call can ask for more than 128. Everything after the 128th event is dropped, and the core and the echo pool count those NoteOffs as sent, so no later flush repeats them.

**Consequence.** In the AUv2 build notes sound too long or hang, and NoteOns go missing. It needs a dense pattern and a buffer of 4096 samples: no tested setting lost anything at 2048 samples or below, so an ordinary session is safe. Lists of 512 and 2048 events (2048 is the SDK's own BaseWrapper size, basewrapper.h:79) lost no NoteOff in any tested setting.

**Evidence.** Code: `data.outputEvents->addEvent(outEvent);` with the result unused, and eventlist.cpp `if (maxSize > fillCount) {...} return kResultFalse;`. Measured on the real Processor with the SDK's EventList at 128, 44.1 kHz, 120 BPM, 8 s held, then 20 s after the keys are released, 4096-sample blocks, all with 1/64, ratchet 4 and 4 echoes at 1/16 with pitch +7. Chord mode with 8 keys: up to 192 events per block, 2680 NoteOns and 2672 NoteOffs lost, 8 pitches still on 20 s after release. Mode Up with a triad: 144 events per block, 733 NoteOns and 503 NoteOffs lost, no pitch on at the end. Chord mode with 4 keys at 174 BPM: 144 per block, 436 NoteOffs lost, none on at the end. The 8-key case asks for 96 per block at 2048 samples and 48 at 1024. 1/16 chord mode, 4 keys, ratchet 4, 3 echoes: 96 at 4096, nothing lost.

**Suggested fix.** plugins/gradus/src/processor/processor.h: add the member `std::bitset<128> owedNoteOffs_{};`. Processor::render in processor.cpp: in the NoteOff branch write `if (data.outputEvents->addEvent(outEvent) != kResultTrue) owedNoteOffs_.set(evt.note);`. Before the `do {` loop over the pieces, when data.outputEvents is set and owedNoteOffs_.any(), send one NoteOff (channel 0, noteId -1, velocity 0, sampleOffset = offset) for each set pitch, clear the bit when addEvent returns kResultTrue, and stop at the first refusal. The owed NoteOffs then go out ahead of every new event of the next call, so a re-struck pitch is not cut. Do not clear the bits in setActive(). A scratch copy of processor.cpp with this change gave 0 hanging pitches in all 17 settings at all block sizes. NoteOns beyond the limit are still dropped. To keep those as well, raise outputEvents.setMaxSize (128) in auwrapper.mm:493 to 2048 with a configure-time patched copy, as cmake/KrateVstguiPatch.cmake does.

**Failing test.** TEST_CASE("Gradus: a NoteOff that the host's full event list refuses goes out in the next block", "[gradus][processor][overflow][stuck]") in plugins/gradus/tests/unit/processor/event_cap_overflow_test.cpp. Use an IEventList whose addEvent returns kResultFalse once it holds `capacity` events. Section 1: hold note 60 (Live, mode Up, 1/16), blocks of 512, release the key after the first NoteOn arrived, set capacity to 0 until one NoteOff was refused, restore it to 2048, run 1 block, and assert that it holds a NoteOff for 60 at sampleOffset 0 and that on and off counts match. Section 2: capacity 128, blocks of 4096, 44.1 kHz, 120 BPM, chord mode, 8 held notes, kArpNoteValueId = 1/29, ratchet lane length 1 with step 0 = 4, MIDI delay lane length 1 with step 0 active, 4 repeats at note value index 7, pitch +7, decay 0, and a pitch lane of 8 steps from -12 to +9 in threes; 8 s held, 20 s released: REQUIRE that events were refused, and assert that the last delivered event of every pitch is a NoteOff (today 8 pitches stay on).

**Verification.** Round 1, confirmed: Processor::render ignores addEvent's result for NoteOns and NoteOffs (plugins/gradus/src/processor/processor.cpp:573, 581) and loops over several 128-event pieces per call with nothing carrying a refused NoteOff forward, while the AUv2 wrapper sizes the output list to 128 (auwrapper.mm:493; AUv3Wrapper.mm:930 does the same) and the SDK EventList refuses past that (eventlist.cpp:67). The overflow follows by arithmetic: 1/64 at 120 BPM and 44.1 kHz is 1378 samples, so a 4096-sample call holds about 3 steps of 8 chord notes x 4 ratchets x 2 = 192 events. It needs an extreme pattern and a very large AU buffer; the quoted loss counts were not re-run and no probe for them is saved in specs/gradus-audit/probes/.

#### GRA-F301 — One key held on two MIDI channels: the first release ends the note for both

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** followup-3 | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.h:385-403`

**Problem.** A defect. The processor passes only the pitch on (dispatchMidiEvent drops channel and note id), and HeldNoteBuffer keeps one entry per pitch with no count of the keys that hold it. The first NoteOff removes the entry although physicalKeysHeld_ still counts one key. In Sequencer mode the same removal drops the transpose key (read in the code, not measured).

**Consequence.** With two keyboards, a keyboard plus a clip, or an MPE controller on one Gradus, a note both sources hold vanishes from the pattern, or the arp stops, while a key is still down. Only pressing the key again brings it back. Latch Hold and Add are not affected.

**Evidence.** Measured on the real Processor, default settings, 120 BPM, windows of 2 s. Key 60 down on channels 0 and 1: 8 NoteOns; channel 0 released, channel 1 still down: 0 NoteOns. Chord 60 64 67 with 60 on both channels: 60 x3, 64 x3, 67 x2; after channel 1 releases 60 (channel 0 still holds it): 64 x4, 67 x4, no 60. Code: `case LatchMode::Off: // Remove from held buffer  heldNotes_.noteOff(note);` and processor.cpp:406-408 `void Processor::onNoteOff(int16 pitch) noexcept { arpCore_.noteOff(static_cast<uint8_t>(pitch)); }`.

**Suggested fix.** arpeggiator_core.h, ArpeggiatorCore: add `std::array<uint8_t, 128> keyDownCount_{}`, cleared in reset(). noteOn adds one (saturating) for note < 128. noteOff subtracts one if it is above 0 and, in the Latch Off and the Sequencer branches, calls heldNotes_.noteOff only when the count reaches 0; physicalKeysHeld_ stays as it is. A release without a counted press keeps today's path. Ruinae shares the code: do it together with the fix of RUI-001, whose keyToHeldNote_ entry must then also stay until the count is 0.

**Failing test.** TEST_CASE("ArpeggiatorCore: a pitch pressed twice stays held until its second release", "[processors][arpeggiator_core]") in dsp/tests/unit/processors/arpeggiator_core_core_test.cpp: Latch Off, noteOn(60) twice, noteOff(60) once: heldNotes().size() is 1 and NoteOns go on for 2 s; second noteOff(60): the buffer is empty and no NoteOn follows. Same in Sequencer mode for the held transpose key.

**Verification.** Round 1, confirmed: dispatchMidiEvent passes only the pitch (plugins/shared/src/midi/midi_event_dispatcher.h, processor.cpp:405-408), HeldNoteBuffer::noteOn merges a duplicate pitch into one entry (held_note_buffer.h:97-112), and ArpeggiatorCore::noteOff removes it on the first release in the Sequencer and Latch Off branches (arpeggiator_core.h:390-403) although physicalKeysHeld_ still counts one. No guard or documented decision was found. It needs two sources holding the same pitch, so it is an edge case; Latch Hold and Add are unaffected.

### Low

#### GRA-036 — 7th and 9th chords in Blues, Whole Tone and the Diminished scales contain no new note, only the root or 3rd an octave higher

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** lit-harmony | **At:** `dsp/include/krate/dsp/core/chord_generator.h:107-145`

**Problem.** The chord is stacked as degrees +2, +4, +6, +8 in every scale. This gives a 3rd, 5th, 7th and 9th only in scales with 7 degrees. With 6 degrees +6 is the octave of the root and +8 the octave of the +2 note; with 8 degrees +8 is the octave of the root.

**Consequence.** On every root, '7th' in Blues and Whole Tone is the Triad plus a doubled root, '9th' there has 3 different pitch classes instead of 5, and '9th' in both Diminished scales is the 7th chord plus a doubled root. With an inversion the doubled root falls on the same key: two NoteOns with the same number at the same sample. The chord lane thus loses one or two of its four chord types in 4 of the 16 scales. (The triad in pentatonic scales is pinned by a test as intended and is not part of this.)

**Evidence.** chord_generator.h:108 'constexpr std::array<int, 4> kDiatonicDegrees = {2, 4, 6, 8};'. Measured on root 60: Whole Tone 7th 60 64 68 72, 9th 60 64 68 72 76; Blues 7th 60 65 67 72, 9th 60 65 67 72 77; Diminished W-H and H-W 9th 60 63 66 69 72. ArpeggiatorCore, Whole Tone, 9th, 1st inversion: NoteOn 64, 68, 72, 76, 72 at the same sample.

**Suggested fix.** dsp/include/krate/dsp/core/chord_generator.h, generateChordNotes: choose the degree offsets by ScaleHarmonizer::getScaleIntervals(harmonizer.getScale()).degreeCount: 6 degrees {2, 4, 5, 7}, 8 degrees {2, 4, 6, 9}, otherwise {2, 4, 6, 8}. On C this gives Whole Tone 60 64 68 70 74 (C9 with raised 5th), Blues 60 65 67 70 75 (C7sus4 with raised 9th), Diminished W-H 60 63 66 69 74 and H-W 60 63 66 69 73. Dyad and Triad stay as they are.

**Failing test.** TEST_CASE("ChordGenerator: 7th and 9th chords have distinct pitch classes in every scale", "[chord-generator]") in dsp/tests/unit/core/chord_generator_test.cpp: for all 16 scales and every root in the scale between 48 and 59, Seventh has 4 and Ninth 5 different values of note % 12; and the four C chords listed in the fix come out exactly.

**Sources.** Lipyanskiy, Harmony and Duality: An introduction to music theory, arXiv:2309.10719v4, 2026, Appendix A: 7th chords are 'built by adding a 3rd and 7th to the root and 5th', Table 7 (Dominant 7th C E G Bb, Suspended 7th C F G Bb), 'C9, C11, and C13 extend C7 by adding these tones'; section 5.2 for the whole tone scale (6 notes) and the diminished scale (8 notes). Full text read.; Adegbija, jazznet, arXiv:2302.08632, 2023, section 2: a 7th extension adds a new note to the triad; a tetrad has 4 notes. Full text read.

**Verification.** Round 1, confirmed: Degree offsets are fixed at {2,4,6,8} (chord_generator.h:108,139), so with degreeCount 6 degree +6 is the root octave and +8 repeats +2, and with 8 degrees +8 is the root octave (scale_harmonizer.h:125-132). No dedup follows in arpeggiator_core.cpp:964-985, so an inversion can emit the same key twice. The header documents degree stacking (chord_generator.h:80-86) and a test pins wrapping for a pentatonic triad, so this is a musical limitation in 4 of 16 scales rather than a broken mechanism.

#### GRA-051 — A continuous parameter change in the last reference cell before deactivation is lost

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** process | **At:** `plugins/gradus/src/processor/processor.cpp:109-139`

**Problem.** Continuous points wait in the slicer for the next cell tick (512 samples at 44.1 kHz). setActive(false) does not call slicer_->flushPending(*this), and setActive(true) calls slicer_->reset(), which drops every pending value. block_slicer.h names flushPending as the call for setActive(false), and the eight other plugins with a slicer make it; Gradus is the only one without it.

**Consequence.** A gate, swing, volume or rate value that the host sends in the last 12 ms before it deactivates the plugin, or in a zero-sample flush call followed by a deactivation, disappears. The editor shows the new value while the engine and the saved state have the old one.

**Evidence.** `grep flushPending plugins/*/src` has no hit in plugins/gradus. Measured: kArpGateLengthId = 1.0 sent in the second 256-sample block, or in a zero-sample call, then deactivate and reactivate. getState holds the new value before the reactivation and the old value after it, also after three more blocks.

**Suggested fix.** processor.cpp, Processor::setActive, first line of the else branch (state == false): `slicer_->flushPending(*this);`, before requestPanicNoteOff(). It calls onParam and onParamsDelivered, and it leaves a requested state load alone.

**Failing test.** TEST_CASE("A pending continuous value survives a deactivation", "[processor][gradus][lifecycle]") in plugins/gradus/tests/unit/processor/set_active_flush_test.cpp: run one 256-sample block, send kArpGateLengthId = 1.0 in the next one, setActive(false), setActive(true), run 3 blocks; assert that getState equals the getState bytes of an instance that got the value in its first block. Repeat with a zero-sample call.

**Verification.** Round 1, confirmed: setActive(false) (processor.cpp:125-136) never calls slicer_->flushPending, and setActive(true) calls slicer_->reset(), which runs automation_.reset() and drops pending continuous values (block_slicer.h:448-459); the other slicer plugins call flushPending on deactivation. The loss needs a continuous change within the last cell (at most 512 samples) or a zero-sample flush just before deactivation, so the window is narrow.

#### GRA-057 — Live with the transport stopped: a new Note Value, Tempo Sync or Rate waits for the running step, up to 11.5 s of silence

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** sequencer | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.h:456-474`

**Problem.** setNoteValue, setTempoSync and setFreeRate only store the value. Without a host sync the step clock takes a new length only in beginStepAtEdge, at the end of the step that is running.

**Consequence.** While auditioning with the transport stopped, leaving a long note value (4/1 dotted, 2/1, 1/1) for a short one does nothing until the long step ends, and the arp seems dead. With the host playing the change is immediate.

**Evidence.** Measured with the real Processor, Live, stopped, 120 BPM, key held: 4/1D changed to 1/16 after 1 beat: the next NoteOn comes 11.49 s later. 4/1D changed to free rate: 11.49 s.

**Suggested fix.** arpeggiator_core.{h,cpp}: setNoteValue, setTempoSync and setFreeRate set `stepLengthDirty_ = true` when the value really changes. In processBlockImpl after the firstStepPending_ block: if stepLengthDirty_, clear it, and when the call is not host-synced call stepClock_.setStepSamples(exactStepSamplesFor(syncTempoBPM_, syncSampleRate_, swingStepCounter_ % 2 != 0)) (the counter already names the next step, so the running one has the other parity). MusicalStepClock::setStepSamples keeps the running step's start and finds the next edge, so the next step comes within one new step length.

**Failing test.** TEST_CASE "Live, transport stopped: a shorter note value takes effect within one new step" in plugins/gradus/tests/unit/processor/audition_and_tempo_test.cpp: Live, kPlaying clear, 120 BPM, note value index 29, key 60, run 1 beat, set index 7 (1/16), run 1 s. Assert that the first new NoteOn comes within 0.125 s + 1 block. Today none comes in that second.

**Verification.** Round 1, confirmed: setNoteValue, setTempoSync and setFreeRate only store (arpeggiator_core.h:456-474), and an unsynced clock takes a new length only in beginStepAtEdge (arpeggiator_core.h:1224); Live with a host context runs while stopped (processor.cpp:431) with no valid musical position, and applyParamsToEngine (processor.cpp:957-964) restarts nothing. Low because the wait is bounded by the running step and is only noticeable after leaving note values of about a bar or longer while auditioning stopped.

#### GRA-058 — Echo length comes from the delay time, never from the length of the note it repeats

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** echoes | **At:** `dsp/include/krate/dsp/processors/midi_note_delay.h:294-295`

**Problem.** The base gate is 80 % of the delay time, a choice stated in the comment, so the gate lane, ratchets and ties do not reach the echoes.

**Consequence.** A 1/16 note at 10 % gate (12.5 ms at 120 BPM) with a 1/4 delay returns as 400 ms notes at Gate Scale 100 %.

**Evidence.** `const double baseGateExact = delayExact * 0.8;`

**Suggested fix.** Ask the user for a ruling first; if the echo should follow its note, carry the note's gate in ArpEvent and use it as the base in scheduleEchoes.

**Also reported as.** measured: Echo length follows the delay time, not the note it repeats. The base length of an echo is 0.8 x the delay time. Fix proposed there: midi_note_delay.h: take the source note's length once its NoteOff is known; ask the user first, because every echo preset changes.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### GRA-059 — getTailSamples ignores the velocity decay that ends an echo chain early

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** echoes | **At:** `plugins/gradus/src/processor/processor.cpp:195-214`

**Problem.** The tail counts all set repeats, but scheduleEchoes stops a chain when the echo velocity rounds below 1.

**Consequence.** The reported tail is too long: with 50 % decay and 16 repeats a velocity-127 note has 7 echoes, and with 100 % decay it has none while the full chain is still reported.

**Evidence.** scheduleEchoes: `if (echoVelocity < 1) break;`; the getTailSamples loop reads feedbackCount and gateScaling and never cfg.velocityDecay.

**Suggested fix.** In getTailSamples count the repeats with the same rule for velocity 127 and use that count for n.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### GRA-060 — Markov matrix stays drawn over the piano roll in Sequencer mode

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** editor-wiring | **At:** `plugins/gradus/src/controller/controller_view_sync.cpp:518-527`

**Problem.** With Arp mode Markov and Source Sequencer the inert matrix is only dimmed and mouse-disabled, although the comment says it is hidden.

**Consequence.** A 160x160 translucent panel at (12,120) obscures the piano-roll header and its first columns.

**Evidence.** // Markov editor: hide entirely when Source = Sequencer ... views.markovEditor->setAlphaValue(0.4f);

**Suggested fix.** dimForSource and the kDirtyArpMode branch: setVisible(mode == Markov && !sequencer).

**Verification.** None: nobody checked this finding. Write its failing test first.

#### GRA-061 — No editor control for the Accent velocity amount

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** editor-wiring | **At:** `plugins/gradus/resources/editor.uidesc:1`

**Problem.** The Modifier lane sets Accent steps and the processor applies accentVelocity, but no control-tag exists for that parameter.

**Consequence.** How loud an accent is can only be changed by host automation or the generic parameter view.

**Evidence.** processor.cpp:1037 arpCore_.setAccentVelocity(...); no AccentVelocity in editor.uidesc

**Suggested fix.** Add a Modifier-lane contextual knob for kArpAccentVelocityId.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### GRA-062 — Speed curve: Delete after dragging a point past a neighbour removes the wrong point

**Severity:** low | **Verdict:** CONFIRMED | **Hunter:** editor-wiring | **At:** `plugins/gradus/src/ui/speed_curve_editor.h:299-312`

**Problem.** onMouseUp sorts the points but leaves selectedPointIndex_ at the pre-sort index.

**Consequence.** The selection ring jumps to another point and Delete erases it.

**Evidence.** data_.sortPoints(); notifyCurveChanged(); // selectedPointIndex_ not updated

**Suggested fix.** onMouseUp: find the dragged point again after sortPoints and reassign selectedPointIndex_.

**Raised from low.** Points can be dragged past neighbours, the selection index is not updated after the sort, and Delete then erases a different point the user drew: silent loss of an edit, an edge-case defect.

**Verification.** Round 1, confirmed: onMouseDown stores selectedPointIndex_ = dragIndex_ = ptIdx (speed_curve_editor.h:232-236), and onMouseUp calls data_.sortPoints() (:351), which reorders interior points by x (speed_curve_data.h:72-81) without updating the index. After a point is dragged past a neighbour, the ring and onKeyDown's erase(begin()+selectedPointIndex_) (:368-376) hit the neighbour, and nothing else resets the index. It needs at least two interior points and a crossing drag, the ring shows the wrong point before Delete is pressed, and only an editor curve edit is lost.

#### GRA-063 — Ratchet hits left over from a shortened step play inside a following rest

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lanes | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.cpp:838-866`

**Problem.** The rest, Euclidean, condition and tie paths do not clear ratchetSubStepsRemaining_, so when the rate or tempo shortens a running ratchet step its last hits fall into the silent step.

**Consequence.** Notes sound in a rest once after a rate change.

**Evidence.** Ratchet 4 then rest, rate 1/16 to 1/32 at sample 1920: '3000 skip 0, 3000 ON 60v100, 4200 off 60, 4500 ON 60v100'.

**Suggested fix.** ArpeggiatorCore::fireStep: set ratchetSubStepsRemaining_ = 0 at its start; the ratchet branch arms it again.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### GRA-064 — Length Jitter shortens a cycle by dropping its first steps, so the lane loses its downbeat

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lanes | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.cpp:661-670`

**Problem.** After a wrap to step 0 a positive jitter advances the lane again, so the new cycle starts at step 1 to 4 instead of ending early.

**Consequence.** Steps 0 to 3 are missing in the shortened cycles, while lengthened cycles hold step 0.

**Evidence.** 8-step lane, jitter 4, 3200 steps: step 1 played 261 times, step 2 310, step 3 363, steps 4 to 7 about 410 each.

**Suggested fix.** ArpeggiatorCore advanceLaneBySpeed: draw the jitter at the wrap as the length of the new cycle and wrap to step 0 that many steps before the end.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### GRA-065 — Jazz and Classical Markov presets use chord-root progressions as melody steps, so they leap as much as the 'wide jumps' preset

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lit-generative | **At:** `dsp/include/krate/dsp/processors/markov_matrices.h:51-118`

**Problem.** The ii-V-I and I-IV-V-I rows describe chord successions, but the code applies them to single notes and calls it voice leading.

**Consequence.** On a full scale the presets do not differ in leapiness: Ambient, which promises wide jumps, leaps no more than Jazz.

**Evidence.** Computed share of moves of 3 or more degrees with all 7 degrees held: Jazz 0.62, Ambient 0.61, Classical 0.59, Uniform 0.48, Minimal 0.10; V to I is 0.55 and 0.60, IV to V 0.50 and 0.60.

**Suggested fix.** markov_matrices.h and MANUAL.md: call Jazz and Classical root-motion presets, or mix more weight into the neighbouring degrees of their rows.

**Sources.** D. Tymoczko and M. Newman, Computational music analysis from first principles, 2024, arXiv:2407.21130, discussion of Fig. 10: 'V chords generally go to I chords but not IV chords' is a chord-to-chord grammar measured on chorales; K. Lee, A System for Acoustic Chord Transcription and Key Extraction from Audio Using Hidden Markov Models Trained on Synthesized Audio, PhD thesis, Stanford, 2008, sections 3.3.3 and 4.3, Figs. 3.12 and 4.7: trained transition matrices over chords per genre, frame by frame, not over melody notes; V. Dawin and D. Volchenkov, Markov chain analysis of musical dice games, 2010, arXiv:1004.4198, section 2: single-voice note transitions cluster along the main diagonal

**Verification.** None: nobody checked this finding. Write its failing test first.

#### GRA-066 — Every Gradus instance uses the same random seeds, so two instances make the same random choices

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lit-generative | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.h:1850-1857, 1901-1906`

**Problem.** Selector, condition, Dice, humanize and jitter generators start from fixed constants at every prepare or activation in every instance.

**Consequence.** Two started-together instances with Prob 50 % on all steps fire on the same steps 100 % of the time instead of 50 %, and the first Dice press always gives the same pattern; the repeatable start itself is intended.

**Evidence.** `static constexpr uint32_t kSelectorSeed = 42;` and `kConditionSeed = 7919;`, put back by reseedRandomState().

**Suggested fix.** Derive the six seeds with deriveStreamSeed from one per-instance seed kept in the state, default the constants of today.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### GRA-067 — The Transpose value reads 'st' although it counts scale degrees when a scale is on

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lit-harmony | **At:** `plugins/gradus/src/parameters/arpeggiator_params.h:1440-1446`

**Problem.** The value text is always '%+d st', while fireStep applies the number as scale degrees in every scale but Chromatic.

**Consequence.** In a major scale '+7 st' is an octave (12 semitones) and '+24 st' is 41 semitones on the root.

**Evidence.** arpeggiator_params.h:1443 'snprintf(text, sizeof(text), "%+d st", semi);' against arpeggiator_core.cpp:1010-1013; the pitch lane editor does switch between 'deg' and 'st'.

**Suggested fix.** Show 'steps' in formatArpParam for kArpTransposeId, as the tooltip and the manual do.

**Also reported as.** parameters: Transpose shows semitones but moves scale degrees when a scale is active. Display and unit are "st" while the engine treats the value as scale degrees outside Chromatic. Fix proposed there: Drop the "st" unit or show "steps" when the scale is not Chromatic.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### GRA-068 — The Swing value does not tell its ratio, and the same number means something else on Ratchet Shuffle

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lit-rhythm | **At:** `plugins/shared/src/parameters/arp_params_common.h:361-364`

**Problem.** Swing s gives long:short = (1+s):(1-s), so triplet 2:1 is at 33.3 %, 3:1 at 50 % and 7:1 at 75 %, but the text shows only the percentage and neither tooltip nor manual names a ratio.

**Consequence.** A player who enters 66 % for a triplet feel, as Ratchet Shuffle stores it (66.67 = Triplet, 75 = Dotted), gets 4.9:1; above about 56 % the ratio exceeds the 1:1 to 3.5:1 measured in jazz, where it falls towards 1:1 near 300 BPM.

**Evidence.** Measured at 1/16 and 120 BPM: 33 % = 7980/4020 samples (1.99:1), 50 % = 3:1, 66 % = 4.88:1 (off-beat 41 ms later than a triplet), 75 % = 7:1; code `snprintf(text, sizeof(text), "%.0f%%", ...)`.

**Suggested fix.** arp_params_common.h, the kArpSwingId text: append the ratio, for example "33% (2.0:1)", keep parsing of the plain percentage, and list 33 % = triplet and 50 % = dotted in MANUAL.md line 63.

**Sources.** Dittmar, Pfleiderer, Mueller, ISMIR 2015, section 2.1 (reported averages 1.6 to 2.45, range 0.9 to 3.3, negative correlation with tempo); Friberg and Sundstroem, Swing Ratios and Ensemble Timing in Jazz Performance, Music Perception 2002, read second-hand through Raesaenen et al., 2024 (arXiv 2411.06892), section Swing Ratio (3 to 3.5 at slow tempi, 1 near 300 BPM; Rosanna 1.79)

**Verification.** None: nobody checked this finding. Write its failing test first.

#### GRA-069 — Humanize is white noise, later only: half of the notes stay exactly on the grid and neighbours are unrelated

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lit-rhythm | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.cpp:1071-1082`

**Problem.** Each step draws an independent uniform value of +-20 ms and early values are clamped to the step (ruled), whereas played deviations are about normal with 15 to 22 ms standard deviation and correlated from note to note with long-range memory.

**Consequence.** Full Humanize sounds like scattered single late notes rather than a player who drifts around the beat, and the pattern sits 5 ms late on average; the error does not accumulate.

**Evidence.** 32000 steps at Humanize 100 %: mean +5.00 ms, standard deviation 6.45 ms, 50.1 % exactly on the grid, lag-1 correlation -0.001; published correlation between neighbouring notes is mostly 0.2 to 0.8.

**Suggested fix.** arpeggiator_core.cpp, fireStep: optionally replace timingRand by a correlated source, for example a slow first-order component plus a smaller white one, with the same range and the same number of random draws; this is a sound change for the user to decide.

**Sources.** Datseris et al., Does it Swing?, 2019 (arXiv 1904.03442), section 2.1 and Table 1 (sigma 18.5 +- 2 ms, neighbour correlations); Sogorski, Geisel, Priesemann, Correlated Microtiming Deviations in Jazz and Rock Music, 2017 (arXiv 1710.05608), abstract and introduction (power-law spectra, exponent 0.5 to 1.5, against 0 for independent deviations)

**Verification.** None: nobody checked this finding. Write its failing test first.

#### GRA-070 — 24 of the 40 published Euclidean rhythms start on another onset at Rotation 0, among them the cinquillo E(5,8)

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lit-rhythm | **At:** `dsp/include/krate/dsp/core/euclidean_pattern.h:9`

**Problem.** The accumulator gives the same necklace as the published table for all 40 rhythms, but puts the long gaps first, so the start differs, and nothing in the manual says so or that Rotation moves the hits earlier.

**Consequence.** Hits 5, Steps 8 plays x.x.xx.x instead of the cinquillo x.xx.xx. ; the player must find Rotation 2.

**Evidence.** Compared by program: same start for 16 of 40 (E(3,8) and E(5,12) included), same up to rotation for 40 of 40, and maximally even for all 496 patterns up to n = 32; code `pattern >> rotation`.

**Suggested fix.** Keep the engine, because presets depend on it; correct the comment in euclidean_pattern.h and add to MANUAL.md line 69 the direction of Rotation and the settings of the well-known rhythms (cinquillo 5/8 Rotation 2, bossa-nova 5/16 Rotation 4, West African bell 7/12 Rotation 4).

**Sources.** Demaine et al., The Distance Geometry of Music, 2007 (arXiv 0705.4085), section 2.4, list of Euclidean rhythms

**Verification.** None: nobody checked this finding. Write its failing test first.

#### GRA-071 — The speed-curve preset Sine is flat where a sine is steepest, and Triangle and Saw are S-curves

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lit-rhythm | **At:** `plugins/gradus/src/ui/speed_curve_presets.h:50-60, 81-129`

**Problem.** All preset points get horizontal Bezier handles, so the sine has a plateau at each zero crossing and makeLinearPoint ("no curvature") produces an ease-in, ease-out shape.

**Consequence.** The lane speed differs from the named shape by up to 32 % of the lane speed (Sine) or 20 % (Triangle, Saw) at 100 % depth; the editor draws the same shape, so nothing is hidden.

**Evidence.** Baked tables against the ideal shapes: Sine error at most 0.158 (at x = 1/16 it is 0.54 instead of 0.68), Triangle 0.098, Saw Up and Down 0.095.

**Suggested fix.** speed_curve_presets.h: give the sine's zero-crossing points handles along the tangent (slope +-pi), and put the handles of Triangle and Saw on the straight line between the points.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### GRA-072 — Build and Drop plays one pitch class of a 4-note chord until Fill is pressed

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** measured | **At:** `tools/gradus_preset_generator.cpp:1690-1696`

**Problem.** Only every 4th step passes its condition and skipped steps use up an arp note, so a 4-note chord always lands on the same key.

**Consequence.** The main part is one note in three octaves with 4-note chords.

**Evidence.** cond16 = Always, Fill, Fill, Fill repeated; measured with four keys: 3 pitches, all B.

**Suggested fix.** gradus_preset_generator.cpp, Build and Drop: move one of the four Always steps, for example to steps 1, 4, 9 and 14.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### GRA-073 — Spice without Dice only flattens the pattern

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** measured | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.h:227-230`

**Problem.** Until Dice is pressed the overlays are velocity 1, gate 1, ratchet 1 and condition Always, and they are not saved with a preset.

**Consequence.** In the 12 factory presets that turn Spice up (for example Chaos Garden and Cosmic Entropy) it pulls the lanes flat instead of varying them.

**Evidence.** 'velocityOverlay_.fill(1.0f);'; measured without Dice: mean velocity 51 becomes 64, 76 and 100 at Spice 25, 50 and 100 %.

**Suggested fix.** arpeggiator_core.cpp, fireStep: leave the Spice blend out until the first Dice, or start with a diced overlay; ask the user which.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### GRA-074 — A flat speed curve at depth 100 % makes a lane lose one step

**Severity:** low | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.cpp:626-643`

**Problem.** The baked flat curve is 0.49999997 at some points, so the speed is just below 1, the accumulator misses the threshold once and the lane lags by one step from then on.

**Consequence.** Lanes of length 3 or 7 go out of phase with the others although the curve is flat.

**Evidence.** 'while (accum >= threshold)' without a tolerance; measured: 62 of 64 notes get another velocity at length 3 and 7, depth 1.0; table minimum 0.499999970.

**Suggested fix.** arpeggiator_core.cpp, advanceLaneBySpeed: compare accum + 1e-4f >= threshold and store std::max(0.0f, accum - threshold).

**Raised from low.** A flat (neutral) speed curve at high depth makes a lane drop a step for good, so lanes of other lengths go out of phase and play wrong values from then on (measured 62 of 64 notes).

**Verification.** Round 1, confirmed: advanceLaneBySpeed computes speed *= 1 + (curveVal-0.5)*2*depth and tests accum >= 1.0 with no tolerance (arpeggiator_core.cpp:626-643), and the baked flat table reaches 0.49999997 (speed_curve_data.h bakeToTable). A host build of the real bake with that loop shows exactly one step lost once (not cumulative) at depth 0.75 and 1.0 for most lengths from 3 to 31 (3, 6, 7, 9-15, 17-31), and none at depth 0.25 or 0.5 (the default, arpeggiator_params.h:261) or at lengths such as 5, 8, 16 and 32. It needs an enabled curve that is still flat with depth raised above the default, so it is an edge case, although the lane then stays one step out of phase.

#### GRA-075 — Arp Slide Time does nothing in Gradus

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** measured | **At:** `plugins/gradus/src/parameters/arpeggiator_params.h:800-803`

**Problem.** The parameter is registered automatable, but the engine only stores the time and the audition has no glide.

**Consequence.** A visible automation lane without any effect.

**Evidence.** 'slideTimeMs_{60.0f}; ///< ... Stored for API symmetry.'; measured: 5 values give equal events and equal audio.

**Suggested fix.** arpeggiator_params.h: register kArpSlideTimeId hidden and not automatable, or give AuditionVoice a glide.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### GRA-076 — Strum or Humanize: releasing the keys before a delayed note starts sends a note-off for a note that never started

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** measured | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.h:1479-1493, 1709-1716`

**Problem.** releaseArpNote drops the waiting NoteOn but still sends the NoteOff, and emitPanicNoteOffs releases every tracked note, also those that still wait.

**Consequence.** Stray note-offs; harmless for most synths, but they can end the same pitch played by hand on the channel.

**Evidence.** Measured (B4): chord Triad with strum 50 ms: 34 of 100 runs with one key and 45 of 100 with keys at random; humanize 100 %: 3 and 9 of 100.

**Suggested fix.** arpeggiator_core.h: send no NoteOff for a note whose NoteOn was taken out of the deferred queue, in releaseArpNote and emitPanicNoteOffs.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### GRA-077 — Humanize plays notes out of order when the step is shorter than 20 ms

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** measured | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.cpp:1075-1082`

**Problem.** The late offset goes up to 20 ms whatever the step length is.

**Consequence.** At the fastest rates a note can sound after the next one.

**Evidence.** 'sampleRate_ * 0.020f'; measured at 240 BPM and humanize 100 %: 2115 of 5000 notes out of order at 1/64T, 880 of 5000 at 1/64.

**Suggested fix.** arpeggiator_core.cpp, fireStep: limit maxTimingOffsetSamples to half of currentStepDuration_ (of the sub-step with a ratchet).

**Verification.** None: nobody checked this finding. Write its failing test first.

#### GRA-078 — The reported tail is too short after the tempo goes up while synced echoes wait

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** measured | **At:** `plugins/gradus/src/processor/processor.cpp:195-214`

**Problem.** getTailSamples uses the present tempo, while waiting echoes keep the delay time of the tempo at which they were made.

**Consequence.** A host that stops the plugin at the end of the tail cuts the last echoes.

**Evidence.** 'dropdownToDelayMs(cfg.noteValueIndex, tempo)'; measured (E3): 1/4 x 4, 60 to 240 BPM: the tail ends 158560 samples before the last event.

**Suggested fix.** Rescale the waiting synced echoes on a tempo change in MidiNoteDelay::process; the tail is then right.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### GRA-079 — Changing Latch from Add to Hold with no key down makes the next chord join the old one instead of replacing it

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** modes | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.h:499-501`

**Problem.** latchActive_ is set only by a release in Hold mode, so after Add it is false and noteOn does not clear the old notes.

**Consequence.** The first chord after the switch is merged with everything Add collected, against 'new keys replace'.

**Evidence.** `latchMode_ = mode;` only; measured: 60 64 67 latched in Add, switch to Hold, press 62 65 69: held are 60 62 64 65 67 69.

**Suggested fix.** arpeggiator_core.h, setLatchMode: on a change to Hold set `latchActive_ = (physicalKeysHeld_ == 0 && !heldNotes_.empty())`.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### GRA-080 — Arp Operating Mode and Arp MIDI Out are visible automatable parameters that do nothing

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** parameters | **At:** `plugins/gradus/src/parameters/arpeggiator_params.h:648-652`

**Problem.** Both are registered without kIsHidden although Gradus always runs MIDI mode and always outputs.

**Consequence.** A host user selecting Off sees no change.

**Evidence.** applyParamsToEngine calls arpCore_.setEnabled(true) unconditionally; midiOut is never read by the engine.

**Suggested fix.** Register both with kIsHidden and without kCanAutomate.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### GRA-081 — Switching the audition off during a note cuts it with a click

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** process | **At:** `plugins/gradus/src/processor/processor.cpp:604-612`

**Problem.** With audition off nothing renders and resetAuditionVoices() silences every voice at once.

**Consequence.** The monitor clicks when it is switched off during a note.

**Evidence.** `if (!auditionOn && anyAuditionVoiceActive()) { ... resetAuditionVoices(); }`

**Suggested fix.** On the switch release all voices and keep rendering until the last 30 ms release has ended.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### GRA-F102 — Tresillo E(3,8) plays only 3 of the 8 notes of a 4-note chord over two octaves

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** followup-1 | **At:** `tools/gradus_preset_generator.cpp:879-886`

**Problem.** Up mode over 2 octaves of 4 keys has a cycle of 8 notes, the same as the 8 Euclidean steps, and the note order also advances on rests.

**Consequence.** Every bar repeats the same three notes, and the other five never sound (same effect as GRA-072, another preset).

**Evidence.** audit_audibility-presets.csv, Tresillo with C3 E3 G3 B3 held: 129 notes, 3 pitches, pitch classes 0 7 11, range 48 to 67; hits are on steps 0, 3 and 6.

**Suggested fix.** tools/gradus_preset_generator.cpp, Tresillo: use kModeUpDown, whose 14-note cycle does not lock to 8 steps.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### GRA-F103 — Tresillo E(3,8): the velocity lane puts ghost values on the Euclidean hits and the strong ones on rests

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** followup-1 | **At:** `tools/gradus_preset_generator.cpp:887-889`

**Problem.** The comment says 'strong on euclidean hits, ghost between', but the lane has 5 steps, so hits 0, 3 and 6 of the first bar read 1.0, 0.35 and 0.4.

**Consequence.** The second and third tresillo hits start as ghosts, and the accent moves from bar to bar.

**Evidence.** 'float vel5[] = {1.0f, 0.4f, 0.85f, 0.35f, 0.9f};' with setEuclidean(p.state, true, 3, 8, 0).

**Suggested fix.** tools/gradus_preset_generator.cpp, Tresillo: use an 8-step lane {1.0, 0.4, 0.4, 0.85, 0.35, 0.35, 0.9, 0.4}.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### GRA-F104 — Chaos Matrix: six of the eleven pitch steps never sound, because the pitch lane is as long as the Euclidean cycle

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** followup-1 | **At:** `tools/gradus_preset_generator.cpp:2055-2064`

**Problem.** E(5,11,2) hits steps 1, 3, 5, 7 and 9, and the 11-step pitch lane advances in lockstep with it.

**Consequence.** The steps 0, 3, -3, -9, -12 and 5 always fall on rests, so half of the programmed pitch lane is dead.

**Evidence.** 'setEuclidean(p.state, true, 5, 11, 2);' and 'int32_t pitch11[] = {0, -6, 3, 9, -3, 6, -9, 12, -12, 1, 5};'; arpeggiator_core.cpp:728-731 says all lanes advance on Euclidean rests.

**Suggested fix.** tools/gradus_preset_generator.cpp, Chaos Matrix: drop the last pitch step (length 10), so that the lane shifts against the 11 Euclidean steps.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### GRA-F105 — Acid Stab: the 'octave jumps for aggression' all sit on ghost steps of 7 to 9 ms

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** followup-1 | **At:** `tools/gradus_preset_generator.cpp:716-724`

**Problem.** The jumps are on steps 1, 3 and 5, where the velocity lane holds 0.3, 0.25 and 0.3 and the gate lane 0.2, 0.15 and 0.2 of a 35 % gate.

**Consequence.** At 120 BPM the jumps are 6.6 to 8.8 ms long at under a third of the velocity, so they are barely heard.

**Evidence.** 'vel8[] = {1.0f, 0.3f, 1.0f, 0.25f, 1.0f, 0.3f, 0.9f, 1.0f}', 'gate8[] = {0.3f, 0.2f, 0.35f, 0.15f, 0.3f, 0.2f, 1.2f, 0.25f}', 'pitch8[] = {0, 12, 0, -12, 0, 12, 0, 0}'; 125 ms * 0.35 * 0.15 = 6.6 ms (computed).

**Suggested fix.** tools/gradus_preset_generator.cpp, Acid Stab: move the jumps to the accented steps 2, 4 and 7.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### GRA-F302 — Missing feature, user decision: All Sound Off and All Notes Off (CC 120 / 123) stop neither a latched arp nor an echo chain

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** followup-3 | **At:** `plugins/gradus/src/controller/controller.h:34-35`

**Problem.** A missing feature, not a broken one. The controller has no IMidiMapping, so hosts have no parameter to send CC 120 / 123 to, and the processor ignores the event form too. Gradus has no panic button or parameter either. Held keys leave the engine only through a NoteOff of the same pitch, reset() on activation, or Play in Sequencer mode; waiting echoes run to their end.

**Consequence.** A panic from the keyboard or the host silences the synth behind Gradus for a moment, then the next step or echo plays again. In Live the transport does not stop a latched arp, so the user must deactivate the plugin, or set Latch to Off and then tap each latched key once more. If a host or keyboard sends CC 123 in place of NoteOffs, the keys stay held for ever, and with Latch Hold every later chord is added to the old one.

**Evidence.** Measured on the real Processor, transport stopped, 120 BPM; CC 120 and 123 sent as kLegacyMIDICCOutEvent, the only form it could receive today. Latch Off, keys 60 and 64, no NoteOffs: 240 NoteOns from 2 to 62 s after the CCs. Latch Add: 8 NoteOns in 2 s before and 8 after. Echoes (16 repeats, 2000 ms, no decay): all 16 came after the CCs, the last 32.0 s after the note; switching all delay steps off after the key also left 16. Latch Hold, 60 held, CC 123 without a NoteOff, then 72, 74 and 76 one after another: 60, 72, 74 and 76 all play. Code: `class Controller : public Steinberg::Vst::EditControllerEx1, public VSTGUI::VST3EditorDelegate`.

**Suggested fix.** If the user wants it: plugin_ids.h, one hidden, unsaved parameter kMidiPanicId outside 3000-3811 and 4000-4003. controller.h / .cpp: implement IMidiMapping as plugins/vorago/src/controller/controller.h does; bus 0, any channel, kCtrlAllSoundsOff and kCtrlAllNotesOff -> kMidiPanicId. ArpeggiatorCore: new allNotesOff(): heldNotes_.clear(), physicalKeysHeld_ = 0, latchActive_ = false, requestPanicNoteOff(). Processor::onParam: on every delivered point of kMidiPanicId, value 0 included (CC 123 carries 0), call arpCore_.allNotesOff() and midiDelay_.flushWithNoteOffs(). The pattern of Sequencer mode goes on with the transport. An editor button could use the same path. Keep the ID out of getState.

**Failing test.** TEST_CASE("Gradus: CC 123 ends a latched arp and its echoes", "[gradus][processor][midi]") in plugins/gradus/tests/unit/processor/midi_controllers_test.cpp (new, add it to CMakeLists.txt): the controller maps CC 120 and 123 on bus 0. Latch Hold, echoes on, play and release 60, run 1 s, send the mapped parameter: every sounding note gets its NoteOff in that block, no NoteOn in the next 5 s, and the next key plays alone.

**Verification.** Round 1, confirmed: Controller implements no IMidiMapping (controller.h:34-35) and the dispatcher handles a legacy CC event only as pitch bend for handlers with onPitchBend (midi_event_dispatcher.h, kLegacyMIDICCOutEvent case), so CC 120/123 cannot clear held_, latch or echoes; no documented decision was found. This is a missing feature: echo chains are finite and a latch is a deliberate setting. The stuck-key scenario, a host sending CC 123 instead of NoteOffs, is speculative.

#### GRA-F303 — Missing feature, user decision: the sustain pedal (CC 64) does not hold the arp

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** followup-3 | **At:** `plugins/gradus/src/controller/controller.h:34-35`

**Problem.** A missing feature, not a broken one. Without IMidiMapping the pedal never reaches the processor, and the manual does not say so. Ruinae does not map CC 64 either (pitch bend, channel pressure and mod wheel only); Vorago and Profundum do. Latch Hold keeps the notes too, but it is a setting, and letting go does not end it: a new chord replaces the old one.

**Consequence.** A player who holds the pedal and lifts the hands hears the arp stop at once. The pedal is the usual way to hold an arp for a few bars and then end it with the foot; Latch has no such end.

**Evidence.** Measured on the real Processor, 120 BPM, windows of 2 s, CC 64 = 127 sent as kLegacyMIDICCOutEvent before the key. Pedal and key 60 down: 8 NoteOns; key released, pedal still down: 0 NoteOns. Same gesture with Latch Hold and no pedal: 8 and 8. plugins/ruinae/src/controller/controller.cpp:400-412 handles kPitchBend, kAfterTouch and kCtrlModWheel, `default: return Steinberg::kResultFalse;`.

**Suggested fix.** If the user wants it: a hidden, unsaved parameter kMidiSustainId outside 3000-3811 and 4000-4003, mapped from kCtrlSustainOnOff through IMidiMapping (model: kSustainPedalId in plugins/vorago/src). Processor: a count of deferred releases per pitch. While the pedal is down (value >= 0.5), onNoteOff adds to the count instead of calling arpCore_.noteOff; pedal up sends the deferred releases. Clear the counts in setActive, on Play in Sequencer mode, where arpCore_.reset() runs, and on a panic. Needs the key count of the two-channel finding, so that a key pressed again under the pedal is not ended early. Ask the user whether Sequencer mode should hold the transpose key too, and whether Ruinae's arp should follow.

**Failing test.** TEST_CASE("Gradus: the sustain pedal holds the arp until it is released", "[gradus][processor][midi]") in plugins/gradus/tests/unit/processor/midi_controllers_test.cpp: the controller maps CC 64 on bus 0. Latch Off, pedal down, press and release 60: NoteOns go on for 2 s. Pedal up: no NoteOn after that, and as many NoteOffs as NoteOns. Key still down at pedal up: the arp goes on.

**Verification.** Round 1, confirmed: Gradus has no IMidiMapping (controller.h:34-35) and no sustain handling in processor.cpp, so CC 64 never reaches the engine and a released key leaves the Latch Off arp at once (arpeggiator_core.h:396-403). Neither the manual nor the CHANGELOG promises pedal support, and Latch Hold/Add cover holding a pattern, so this is a feature request rather than a defect.

#### GRA-F304 — Missing feature, user decision: pitch bend, mod wheel and aftertouch do not pass through to the instrument behind Gradus

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** followup-3 | **At:** `plugins/shared/src/midi/midi_event_dispatcher.h:139-154`

**Problem.** A missing feature: Gradus receives no controllers and puts only notes into data.outputEvents.

**Consequence.** Who plays a synth through Gradus cannot bend, use the wheel or use pressure unless the keyboard is also routed to the synth, where its notes then sound twice.

**Evidence.** Measured on the real Processor: pitch bend, CC 1, channel and poly pressure in, 0 events other than notes out.

**Suggested fix.** If the user wants it: map them through IMidiMapping to hidden, unsaved parameters and send them on as kLegacyMIDICCOutEvent on channel 0; otherwise say in MANUAL.md that only notes pass.

**Verification.** None: nobody checked this finding. Write its failing test first.

## Appendix A — Refuted findings

| ID | Title | File | Why |
|---|---|---|---|
| GRA-024 | Echoes shifted past MIDI 0 or 127 are clamped and repeat a wrong pitch | dsp/include/krate/dsp/processors/midi_note_delay.h:313-314 | Round 1, refuted: The clamp is real (midi_note_delay.h:312-314) but is a deliberate, stated behaviour: the code comment says 'clamped to MIDI 0-127' and two tests pin it (midi_note_delay_test.cpp:421 and :446). It shows only when the shifted repeats leave the MIDI range; ending the chain instead is a design preference. |
| GRA-055 | Retrigger Beat misses the bar line when the step length does not divide the bar | dsp/include/krate/dsp/processors/arpeggiator_core.cpp:338-351 | Round 1, refuted: The timing is as described (arpeggiator_core.cpp:340-366 resets lanes and selector without restarting the step clock), but it is the designed behaviour: the comment there deliberately keeps the running step, and specs/_archive2_/070-arpeggiator-core/spec.md:75 says that at a bar boundary the selector resets and the next step starts from the beginning. Restarting the grid on the bar would be a feature change needing a ruling. |

## Appendix B — Gaps the critic named

- **Factory presets: pitch lanes written in semitones but played as scale degrees** (tools/gradus_preset_generator.cpp (setPitchLane calls and comments of the presets with a scaleType), dsp/include/krate/dsp/processors/arpeggiator_core.cpp:980-1016, specs/gradus-audit/probes/audit_audibility-presets.csv): With any scale but Chromatic the engine reads a pitch step as scale degrees. About 20 presets with a scale set steps whose comments and values read as semitones: -12 / 12 as 'octave' jumps move 2.4 octaves in a pentatonic scale and land on another pitch class. The probe row of Acid Hypnotic ('repetitive octave root movement') spans MIDI 29 to 86 with pitch classes 0, 2, 5. Nobody compared the lane contents of the Classic, Acid, Euclidean, Polymetric and Generative presets with their names and comments; the parameters hunter left them out by name.
- **MIDI output of the Audio Unit builds (AUv2 and AUv3 wrappers)** (extern/vst3sdk/public.sdk/source/vst/auv3wrapper/Shared/AUv3Wrapper.mm:861-932, 1233, extern/vst3sdk/public.sdk/source/vst/auwrapper/auwrapper.mm:493, 1585-1634, 2956-2995, extern/vst3sdk/public.sdk/source/vst/hosting/eventlist.cpp, plugins/gradus/src/processor/processor.cpp:548-585, plugins/gradus/MANUAL.md:406): The note stream is the product, and nobody followed it past data.outputEvents->addEvent. In AUv3Wrapper.mm the output event list is declared, sized to 128 and handed to the processor, but no line reads, sends or clears it: the AUv3 build appears to send no MIDI at all, while the manual offers Audio Unit v2/v3. In the AUv2 wrapper the same list holds 128 events per render call, and Gradus ignores the result of addEvent, so a dense block can lose NoteOffs (stuck notes) without a trace.
- **Incoming MIDI other than notes: sustain pedal, All Notes Off, pitch bend, controllers, pressure** (plugins/gradus/src/controller/controller.h, plugins/gradus/src/processor/processor.cpp:365-408, plugins/shared/src/midi/midi_event_dispatcher.h:93-155, dsp/include/krate/dsp/processors/arpeggiator_core.h (noteOn, noteOff, latch, panic), dsp/include/krate/dsp/primitives/held_note_buffer.h): Gradus is a MIDI effect in function, but its controller has no IMidiMapping (Ruinae, Vorago, Profundum and Disrumpo have one) and the processor handles only onNoteOn / onNoteOff. So the sustain pedal does not hold the arp, CC 120 / 123 from a keyboard or a host panic stops neither the arp nor the echoes, and pitch bend, mod wheel and aftertouch played by the user are swallowed instead of reaching the instrument that Gradus drives. No hunter and no earlier audit mentions it, and the manual does not state it.
