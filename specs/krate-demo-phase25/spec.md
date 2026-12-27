# Feature Specification: Krate Demo Phase 25: Later MIDI Actions

**Spec slug:** `krate-demo-phase25`
**Roadmap:** `specs/Krate-demo-roadmap.md` → Phase 25 (lines 1943-1965: components, measurable outcomes, "Does NOT").
Phase 5's MIDI component (:964) and the "Not in the First Prototype" row (:2068) name the same list. Coverage matrix:
"§7.5 MIDI control | Phase 5 (initial actions); Phase 25" (:2247). Dependency Graph: 25 needs 5 and 7. Decisions log
S1 (no AI), S3 (no documentation ingestion), S4 (validation is the only gate), Q3 (Windows only), Q15 (a parameter that is
not automatable gets an instant set, never a ramp).
**Plan sections read in full** (`specs/ai_vst_demo_production_system_plan.md`): §7.4 (:431), §7.5 (:444-480), §9.5 (:572),
§10 and §10.1 (:589-664), §11 (:666-690), §18 (:899-926), §19.2 (:940-946).
**Depends on:**

- Phase 5: the demo host, `schedule.upload`, the note tracker, `transport.panic`, and the refusal of `controlChange` and
  `pitchBend` "until Phase 25" (`specs/krate-demo-phase5/spec.md:94`).
- Phase 7: the demo-file schema, the validator, its rule registry and `FORMAT.md`.
- Phases 6, 8 and 10 as built: the metadata snapshot, the authoring pack and the engine. The roadmap names only 5 and 7 as
  dependencies, but all three exist and carry an action from the file to the plugin, so they change here.

**Probe results read:** `specs/krate-demo/probes/results.md` P1-06 (:167), P1-07 (:196), P1-11 (:326), P1-12 (:346), P5-01
(:1052). No probe measured a MIDI controller. SC-001 and SC-015 therefore measure it in this phase.
**Outside tools:** none. The roadmap names no tool for this phase and this spec adds none. Every statement about MIDI in
VST3 cites the vendored SDK under `extern/vst3sdk/`.

**Status:** DRAFT. Specification only, no implementation. Krate Demo is a Windows application (user ruling 2026-12-15).
The application contains no AI.
**Date:** 2026-12-26. Verified against `feat/krate-demo` at `edd7cdaa2`.

---

## Overview

A demo file can play notes, chords, event lists and patterns today. It cannot bend a note, move the modulation wheel, hold
the sustain pedal or press a key harder: the schema has the event types `controlChange` and `pitchBend`, and the validator
and the host refuse both. On Profundum those four controls reach hidden parameters
(`plugins/profundum/src/controller/controller.cpp:814-836`), so no other action of the format reaches them either.

**What exists afterwards**

- Six new `midi` actions: `pitch_bend`, `mod_wheel`, `sustain_pedal`, `aftertouch`, `control_change`, `program_change`.
- `play_events` accepts the two event types its schema already names.
- The host asks the plugin which parameter each controller moves, and delivers the value at its exact sample.
- `krate-demo metadata` stores what the plugin listens to, and `catalog.json` lists it, so an author sees what works.
- The checker refuses a pedal that is never released and warns about a controller that is not returned.
- When a run ends, for whatever reason, the host returns every controller it moved to its default.

## Scope

In scope:

1. The host: controller mapping, delivery, release (section A).
2. The host protocol and the adapter (section B).
3. The demo-file schema and the six actions (section C).
4. The validator: rules and timeline (section D).
5. Snapshot, catalog and pack (section E).
6. `FORMAT.md` and `AUTHORING.md` (section F).
7. The engine: compile, start values, log, cleanup (section G).
8. The fixture plugin, the test double, test data, checks and the CI step (section H).

Non-goals:

- **Any change to an existing action** (roadmap: "Does NOT: change the demo file's existing actions"). No member of an
  existing action is added, removed or renamed, and a file that is valid today stays valid with the same report (SC-008).
  Existing rules gain cases for the new actions only (FR-036).
- Polyphonic key pressure (DS6), MIDI 2.0 controllers and `IMidiMapping2` (DS2), RPN and NRPN, system exclusive, MIDI clock.
- MIDI output of a plugin, and MIDI learn: the demo never teaches a plugin a controller.
- New event types in patterns. `contracts/midi-pattern/midi-pattern.schema.json` stays version 1 and notes only.
- Any change to a product plugin. A plugin without a mapping stays without one (Iterum, Seraphis, Membrum, Gradus and
  Innexus implement no `IMidiMapping`), and its catalog says so.
- A new quality rule. `too_many_simultaneous_changes` counts controllers too, because plan §9.5 constraint 8 is about every
  change a listener must follow (FR-036). `change_not_heard` and `feature_not_demonstrated` keep judging parameter changes
  only; "Edge cases" gives the reason for each.
- More documentation formats: nothing is needed under S3 (roadmap :1947-1949).
- Onboarding metadata for other plugins (Phases 18 to 20), the graphical editor (24), audio quality checks (26).
- Everything in the roadmap's "Removed or Moved by Ruling".

## Decisions this spec makes (DS)

- **DS1. A controller is a parameter change, found through the plugin's own mapping.** VST3 has no controller event for a
  plugin's input: "MIDI controllers are not transmitted directly to a VST component"; "The host will transform incoming MIDI
  controller data using this interface and transmit them as regular parameter change"
  (`extern/vst3sdk/pluginterfaces/vst/ivsteditcontroller.h`, documentation of `IMidiMapping`, :601-659). So the host calls
  `IMidiMapping::getMidiControllerAssignment` and sends the point through the existing parameter path. The file, the
  validator and the engine name a controller, never a ParamID.
- **DS2. Only `IMidiMapping` is asked, not `IMidiMapping2`.** The newer interface is meant for "a MIDI 2.0 capable host"
  (`extern/vst3sdk/pluginterfaces/vst/ivstmidimapping2.h`, documentation of `IMidiMapping2`), which this host is not, and no
  plugin under `plugins/` implements it. A plugin that offers only the newer one counts as a plugin without a mapping.
- **DS3. Q15 does not limit a controller ("Clarifications", Q1: a reading of Q15 that the user can overrule).** Q15 is about parameter
  actions: a catalog parameter that cannot be automated gets instant sets only. Profundum's Mod Wheel and Channel Pressure
  are hidden and not automatable (`plugins/profundum/src/parameters/performance_params.h:66-81`), yet the plugin maps CC 1
  and channel pressure to them, so it expects a stream of values there. The host therefore checks a controller entry against
  the mapping and not against `kCanAutomate`. The check of `param` entries (`host/src/schedule.cpp:214`) is unchanged.
- **DS4. A controller that moves a catalog parameter is refused, with the name of that parameter ("Clarifications", Q2).**
  The format has one way to change such a parameter: `set_parameter` and `sweep_parameter`. They know its start
  value, log it before and after, and take part in the contradiction rules. A second way would need all of that twice. "MIDI
  CC mappings where relevant" (roadmap) is read as: where a parameter action cannot reach the target. A program parameter is
  the exception (DS7).
  - Consequence today: the only control changes with a fixed target in the nine products are CC 1 (Profundum, Ruinae) and
    CC 64 (Profundum, Vorago) (`getMidiControllerAssignment` in `plugins/<plugin>/src/controller/controller.cpp`).
    Disrumpo maps only what the user taught it. So on these plugins `control_change` reaches nothing that `mod_wheel` and
    `sustain_pedal` do not. It is there for a plugin that maps another CC to a parameter outside its catalog.
- **DS5. Values are whole MIDI numbers, converted by the SDK's own functions.** 0 to 127, and 0 to 16383 for pitch bend with
  8192 as the centre. The host normalises with `midi7BitToNormalized` and `midi14BitToNormalized`
  (`extern/vst3sdk/public.sdk/source/vst/utility/midiconvert.h:118`, :128). Three numbers must be exact, so they are
  branches and not results of the division: 0 gives 0.0, the largest number gives 1.0, and **the controller's default number
  gives the parameter's exact default value.** So "back at its default" is an equality and not a rounding. The host is
  compiled with fast floating point, where a division is not guaranteed to give the same last bit everywhere.
- **DS6. Aftertouch is channel pressure.** `kAfterTouch` is "associated to Channel Pressure"
  (`extern/vst3sdk/pluginterfaces/vst/ivstmidicontrollers.h:104`) and goes through the mapping. Polyphonic pressure is an
  event (`ivstevents.h:87`) with no way to ask whether a plugin reads it, and no product plugin does.
- **DS7. Program change "if supported" means: the plugin has a program parameter.** In VST3 that is a parameter flagged
  `kIsProgramChange` (`ivsteditcontroller.h:97`) of the unit that belongs to the channel (`IUnitInfo::getUnitByBus`,
  `ivstunits.h:210`). No product plugin has one, so the action is proved on the fixture, and the catalog of every product
  says it is not supported. A program can change every value, like a preset, so a program change is treated like
  `load_preset` in all rules about known values. It is not a controller, so the release of FR-010 does not return it. The
  state reset does, for every plugin: it makes a new plugin instance (`host/src/plugin_session.h:68-70`), and a new instance
  has its program parameter at the default, also when the plugin does not store the program in its state (FR-049, SC-015).
- **DS8. A pedal left down is an error; another controller left away from its default is a warning.** The roadmap says "is
  released" for the pedal and "or the rule reports it" for the others. A pressed pedal is a note without an end, which
  constraint 7 already forbids. A wheel left up harms nothing after the segment, because the host returns it (FR-010) and
  the next segment starts from the default state.
- **DS9. A ramp of a controller is made of whole MIDI numbers.** Its points use the spacing of parameter ramps
  (`rampPointStep`, `src/host/transitions.ts`), each rounded to a whole number, and a point equal to the one before is
  left out. That is what a real wheel sends.
- **DS10. The rule `midi_type_not_supported` is removed.** After this phase the host sends every event type the format has, so
  the rule could never fire and could have no rejecting fixture. A plugin without a mapping gets the new rule of FR-034.
- **DS11. All contract changes are additive; every version stays 1.** This is the convention of Phases 9, 12 and 14.
- **DS12. A program change keeps its distance from every other change.** It is one point at an exact sample, so its timing
  class is `fixed` and the schedule is not cut at it. But a program can rewrite every value, and VST3 hands over each
  parameter in a queue of its own (`extern/vst3sdk/pluginterfaces/vst/ivstparameterchanges.h:117`), so two parameters that
  change in one block have no promised order. A set beside a program change could win or lose, while the checker believes one
  of the two. So `settle_too_short` asks for `settleMs` (300 ms) on both sides of a `program_change` (FR-036). The longest
  block is 4096 samples, 93 ms at 44.1 kHz, so the two never share a block.
- **DS13. A preset load and a program change need every controller at rest ("Clarifications", Q4).** Every controller target
  is at its default, so the pedal is up, at each `load_preset` and `program_change`. A plugin may reset its controllers
  there: Profundum's state load puts all four back to their defaults and forgets the notes the pedal holds without releasing
  them (`plugins/profundum/src/processor/processor.cpp:417-419`, :685-686; `plugins/shared/src/midi/sustain_latch.h:67-72`).
  With this rule the checker's model and the plugin cannot disagree.
- **DS14. No order between a controller movement and a note on the same millisecond ("Clarifications", Q5).** A controller
  reaches the plugin as a parameter point and a note as an event, so the host cannot order them, as for a parameter change
  and a note today. The checker accepts such a file and judges the pedal by the worst case.

---

## Functional requirements

### A. The host: mapping, delivery, release

- **FR-001** After a plugin instance is set up, the host reads its controller mapping on the UI thread: event input bus 0,
  channels 0 to 15, controllers 0 to 127, `kAfterTouch` (128) and `kPitchBend` (129). An assignment is kept when its
  ParamID is in the parameter dump and is not read-only; any other is left out and named in the host log. A plugin without
  `IMidiMapping` or without an event input has an empty mapping, which is not an error. [roadmap component 1; DS1, DS2]
- **FR-002** With the mapping the host finds the programs: for each channel the `kIsProgramChange` parameter of the unit that
  `getUnitByBus` returns. A channel for which the plugin names no unit has no programs. Only when the plugin names a unit for
  **no** channel at all, and has exactly one such parameter, that one serves every channel; with two or more there are no
  programs. The number of programs is the parameter's `stepCount` + 1. [roadmap component 1 "program change if supported";
  DS7]
- **FR-003** Mapping and programs are published as part of the immutable snapshot that uploads are checked against
  (`DumpSnapshot` in `host/src/plugin_session.h`), so the IPC thread never calls the plugin. A recreated instance publishes
  them anew. [Phase 5 plan §3.12; Safety]
- **FR-004** On `restartComponent(kMidiCCAssignmentChanged)` the host reads mapping and programs again on the UI thread and
  publishes them at once. The flag is no longer reported as `unhandled` (`host/src/component_handler.cpp:52`). Entries
  already uploaded keep the parameter they were resolved to. [DS1: the SDK's rule for a changed mapping]
- **FR-005** `schedule.upload` accepts four new entry kinds: `controlChange` (controller, value, channel), `pitchBend` (value,
  channel), `channelPressure` (value, channel) and `programChange` (program, channel). The host resolves each to its
  parameter while it checks the upload. A number outside its range, or a program at or above the count, is refused with
  `value_out_of_range`. A controller or program the plugin does not map is refused with the new error name
  `controller_not_mapped`, giving kind, controller and channel. As today, one bad entry refuses the whole upload. [roadmap
  component 1]
- **FR-006** Each accepted entry reaches the plugin as one parameter point at its scheduled sample, in the block and at the
  offset that contain it, and then goes to the edit controller like any applied point. The value is the one of DS5, for a
  program `program / stepCount`. Entries of one sample keep their upload order. Entries count toward the per-parameter
  points of a block in the capacity ledger. [roadmap outcome 1]
- **FR-007** The host's log has one line per applied controller or program entry with kind, controller (for a control change),
  channel, value, scheduled and applied sample, and one line per parameter returned by FR-010 with its ParamID, value and
  sample. Each entry counts in the batch's applied, dropped and mismatch counters. [plan §19.2]
- **FR-008** `host.capabilities` and `host.ready` declare `midi.supported` = `noteOn`, `noteOff`, `controlChange`,
  `pitchBend`, `channelPressure`, `programChange` and `midi.unsupported` = empty. The host's version number rises from 0.3.0
  (`host/CMakeLists.txt:41`). [roadmap outcome 1 "the host declares it supported"]
- **FR-009** The audio thread keeps a set of the parameters that controller entries moved and whose last delivered value is
  not the default. Its size is fixed before processing starts, and it allocates nothing, locks nothing and throws nothing.
  Program entries are not in it. [plan §18; CLAUDE.md, real-time rules]
- **FR-010** On `transport.panic`, and in the block that sends the note-offs of a stop, the host also sends each parameter of
  that set its exact default value at offset 0 and empties the set. [roadmap outcome 2]
  - The point always fits. The schedule is dropped first, so at most one live point of that parameter is already in the
    block, and a queue holds at least 6 points (`kMinPoints`, `host/src/process_config.cpp:28`). No second block is needed, so
    a stop with `tailBlocks` 0 returns everything too.
  - Each returned value then goes to the edit controller on the UI thread, like an applied entry.
  - The replies of `transport.panic` and `process.stop` list what was returned. They are sent after the edit controller has
    the values.
- **FR-020** A run keeps the table of parameter indices it started with, also when the plugin reports another parameter
  list meanwhile. Every entry, live value and returned default of the run reaches the parameter whose ParamID it was
  resolved to. A controller or program whose parameter is new since the start is refused with `controller_not_mapped`,
  and the message advises to stop the run and start it again. After the next start it is accepted. [FR-004, FR-009,
  FR-010]
- **FR-021** While processing is stopped, each value that `param.set` holds for the plugin is delivered by the first
  `state.capture` after it was set and by no later one. So a capture between two sets gives them an order in the plugin.
  Every held value still goes into the first block of the next start. This narrows one clause of Phase 5 FR-144 ("the
  values `param.set` queued since the last run") to the values that no earlier capture has delivered; the rest of that
  FR stands. [FR-014, FR-047, DS12]

### B. Host protocol and adapter

- **FR-011** `plugin.listParameters` returns an optional member `midi`: `controllers` (kind, controller for `controlChange`,
  channel, ParamID, default as a MIDI number) and `programs` (channel, ParamID, count). It holds what the snapshot of FR-003
  holds. [FR-001, FR-002]
- **FR-012** `expandMidi` (`src/host/midi.ts:139`) expands the new forms and the two event types into the entries of FR-005,
  rounding each time once, like a note. A ramp gives the points of DS9: the first is the start value at the start, the last
  is the target at exactly start + duration. [roadmap outcome 1; DS9]
- **FR-013** The adapter compares the kinds an upload needs with `midi.supported` of the running host and refuses a missing one
  with `unsupported_event_type`, before it sends anything. The message says that the host is older than the application. The
  fixed text in `src/host/midi.ts:25` goes. [Edge cases, version mismatch]
- **FR-014** The adapter can set a program while processing is stopped, through `param.set` on the program parameter, and
  drops its cached current values afterwards. Only the start-value pass uses it (FR-047). [DS7]
- **FR-015** `panic()` and `stop()` return the list of FR-010 beside the released notes. [roadmap outcome 2]

### C. The demo file

- **FR-016** The `midi` action has six new forms. `channel` is always optional and 0 when absent. `rampDurationMs` is optional;
  without it the value is set at once. [roadmap component 1; DS11]

  | `action` | Members | Values |
  |---|---|---|
  | `pitch_bend` | `value`, `rampDurationMs`, `channel` | 0 to 16383, centre 8192 |
  | `mod_wheel` | `value`, `rampDurationMs`, `channel` | 0 to 127 |
  | `sustain_pedal` | `down`, `channel` | true or false |
  | `aftertouch` | `value`, `rampDurationMs`, `channel` | 0 to 127, the pressure on the whole channel |
  | `control_change` | `controller`, `value`, `rampDurationMs`, `channel` | controller 0 to 127, value 0 to 127 |
  | `program_change` | `program`, `channel` | 0 up to the plugin's count minus 1 |

- **FR-017** `mod_wheel` is controller 1 and `sustain_pedal` is controller 64 with 127 for down and 0 for up. Every rule judges
  the controller, not the name of the action: a `control_change` of 64 and a `controlChange` event of 64 are pedal
  movements as well. The pedal is down from 64 upward. [roadmap component 2]
- **FR-018** `play_events` accepts `controlChange` (needs `controller` and `value`) and `pitchBend` (needs `value`). Its schema
  text does not change (`midiEvent` in `contracts/demo-file/demo-file.schema.json`); the checker requires the members, as
  it does for notes. The type names `aftertouch` and `programChange` stay unknown there. [roadmap component 1 and "Does
  NOT"; Phase 5 FR-051]
- **FR-019** The action list `ACTION_KINDS` (`src/validator/types.ts:61`) and the timing table (:90) gain the six forms, all
  with the class `fixed`. `program_change` also has a settle rule of its own (DS12, FR-036). [Phase 7 DS8]

### D. The validator

- **FR-030** `midi_value_out_of_range` covers the new numbers: values, controller, channel, a missing `controller` or `value`
  of an event, and a program at or above the count. `allowed` gives the range. `duration_out_of_limits` applies the existing
  ramp limits (10 to 60000 ms) to `rampDurationMs` of a controller. [plan §10.1]
- **FR-031** One timeline resolver serves validator and engine, as today (`resolveSegment`, `src/validator/timeline.ts:147`).
  It gains the controller movements of a segment: target, start, end, start value, end value. The start value is the last
  value the segment gave that target, or its default. A valid file has every target at its default at a `load_preset` and a
  `program_change` (FR-036), so after either one the start value of the next movement is the default, in the checker and in
  the plugin. [Phase 7 DS4; DS13]
- **FR-032** A **target** is what one or more controllers and channels move together. Profundum moves the same parameter from
  all 16 channels (`plugins/profundum/src/controller/controller.cpp:814-836`), so a wheel pushed on channel 0 and returned on
  channel 1 is returned. The rules below work per target; the snapshot numbers the targets (FR-041). [roadmap component 2]
- **FR-033** New rule **`pedal_not_released`**, error, constraint 7: the last pedal value of a target in a segment is 64 or
  more. The path is the action or event that pressed it. [roadmap component 2; DS8]
- **FR-034** New rule **`midi_control_unavailable`**, error, check 9: the plugin does not listen to this controller on this
  channel, or has no programs. The message separates four causes: [plan §10.1]
  - no such mapping: `allowed` lists what exists;
  - the controller moves a catalog parameter: the message names it and advises `set_parameter` (DS4);
  - the plugin has no programs;
  - the snapshot was made before this phase: the message advises to run `krate-demo metadata` again.
- **FR-035** New rule **`controller_not_returned`**, warning: the last value of a target in a segment is not its default. The
  path is the last movement, and `allowed` gives the default. It is not reported for a pedal that already has the finding of
  FR-033. [roadmap component 2; DS8]
- **FR-036** Five existing rules cover the new actions too, each with an extended trigger text. What an existing file gets from
  them stays the same, word for word; a finding about a controller or a program brings its own message and fix hint. [plan
  §9.5, §10.1]
  - `contradictory_parameter`: two ramps of one target overlap, or a value falls inside a ramp.
  - `transition_past_segment_end`: a ramp ends, or an event comes, after the segment's end.
  - `transition_crosses_state_change`: a ramp runs at a `load_preset`, a `program_change` or an instant set of a parameter
    that is not automatable. A `program_change` is also such a point for the ramps and sweeps of parameters. A further
    trigger (DS13): a `load_preset` or a `program_change` comes while a controller target is not at its default, which
    includes a pedal that is down. The path is the `load_preset` or the `program_change`, the message names the controller
    and `allowed` gives its default. A movement at the same time as the load or the program change counts as before it when
    it comes before it in file order, as the existing trigger judges ties. An instant set of a parameter that is not
    automatable does not ask for controllers at rest.
  - `settle_too_short`, for a `program_change` (DS12). After it, the next fixed-time or must-complete action and the next
    controller movement come at least `settleMs` later. Before it, the last instant set, the last end of a ramp or sweep and
    the last controller movement came at least `settleMs` earlier. The time of the movement counts, so an event of a
    `play_events` that began earlier is judged too. The path is the later of the two.
  - `too_many_simultaneous_changes`: each target of a controller that moves within the window counts as one changing item,
    like a parameter. The limit and its key do not change.
- **FR-037** A `program_change` clears the known start values, opens a new span and is a clearing action like `load_preset`.
  It comes only with every controller target at its default and the pedal up (FR-036).
  When the program parameter is itself in the catalog, its new value is known. File order and the order in the plugin agree,
  because DS12 keeps every other change out of its block. [DS7, DS12, DS13]
- **FR-038** A note on channel c whose note-off comes while a pedal is down sounds until that pedal goes up plus the release.
  "A pedal" is any pedal target (FR-032) whose channels include c. The state belongs to the target, whichever channel moved
  it: on Profundum a pedal pressed on channel 1 holds a note of channel 0. With several such targets the last one to go up
  counts. With a pedal that never goes up the note sounds until the segment's end, and only `pedal_not_released` is reported.
  `segment_not_ended`, the "heard" test, `holdable` markers and the points where narration time may be added all use this
  time. `note_past_segment_end` and `note_retriggered` still use the note-off itself.
  - The pedal is judged by the worst case when times are equal (DS14): a note-off at the moment the pedal goes down counts as
    held, and a pedal lifted and pressed at one time counts as never lifted, in either file order. One case has a second
    time to respect: the pedal's last movements of the segment share one time, and the last of them in the file is a
    lift. The pedal is up after it, so `pedal_not_released` is not reported. The note sounds until the later of two
    times: the segment's end, or the release after the lift (after the note-off, when that comes later).
    `segment_not_ended` is reported when that is after the segment's end.
  - In a valid file no pedal is down at a `load_preset` or a `program_change` (FR-036), so no hold of a pedal crosses one. A
    note whose key is down may still sound across it. [Phase 7 DS10; Phase 14 DS6; DS13, DS14]
- **FR-039** While a controller ramp runs, and for `settleMs` after a `program_change`, a marker is not `holdable` and no
  narration time is added. A controller that rests away from its default blocks neither. [Phase 14 DS6]
- **FR-040** `midi_type_not_supported` leaves the registry, its fixture folder and the rules table of `FORMAT.md` (DS10). The
  registry then has 58 - 1 + 3 = 60 rules. `HOST_PROFILE.midi` (`src/validator/host-profile.ts:23`) equals FR-008.
- **FR-058** The checker accepts `rampDurationMs` on a controller whatever the flags of its target parameter are, also when
  the target is not automatable, and the engine and the host send the ramp. No rule and no warning is raised for it. Q15
  stays as it is for parameter actions. [DS3, DS9]
- **FR-059** The checker promises and enforces no order between a controller movement and a note event of the same
  millisecond: it gives no finding for the coincidence itself. The pedal is judged as in FR-038. [DS14]

### E. Snapshot, catalog and pack

- **FR-041** The metadata snapshot gains the optional member `midi`, written by `krate-demo metadata` from FR-011 and always
  present in a new snapshot, also when both lists are empty. It holds no ParamID. A hidden parameter stays out of the
  catalog's parameter list and stays named in the report's line "hidden, left out" (Phase 6 FR-024). [roadmap component 1
  "the pack's catalog"]
  - `controllers`, one entry per group of channels with one target: `type`, `controller` for a control change, `name` (the
    title of the parameter it moves), `channels`, `default` as a MIDI number, `target` (a number from 1), and `parameterId`
    only when the target is a catalog parameter;
  - `programs`: `channels` and `count`, and `parameterId` only when the program parameter is a catalog parameter.
- **FR-042** The report of `krate-demo metadata` has one line with the controllers and one with the programs, or "none".
  [FR-041]
- **FR-043** `tables()` (`src/validator/tables.ts`) marks each of the six actions as supported only when the snapshot offers
  it: `pitch_bend` a pitch-bend entry, `mod_wheel` controller 1, `sustain_pedal` controller 64, `aftertouch` a
  channel-pressure entry, `control_change` any control-change entry, `program_change` a program.
  Controller entries with a `parameterId` do not count (DS4). A program entry counts with or without one: the program
  parameter is the exception of DS4 (DS7). No product plugin has a program parameter, so the catalog of every product
  says that `program_change` is not supported (DS7). [roadmap outcome 1 "the catalog lists it among the action types"]
- **FR-044** `catalog.json` lists the six action kinds with their class and `supported`, and two optional members:
  `midiControllers` (FR-041 without the entries that have a `parameterId`) and `midiPrograms`. Both are absent when the
  snapshot has no `midi` member. The completeness check (`src/authoring/complete.ts`) compares all of them, and
  `midiEventTypes`, in both directions. [roadmap outcome 1]
  - `midiEventTypes` keeps its meaning and its schema: the event types of `play_events`. Today it is a plain copy of
    `HOST_PROFILE.midi` (`src/authoring/catalog.ts:82`). That list now also has `channelPressure` and `programChange`, which
    neither the catalog's schema (`contracts/catalog/catalog.schema.json:99`) nor `play_events` (FR-018) knows.
  - So one function derives the catalog's list: the host profile's kinds that are also types of the `midiEvent` schema.
    `buildCatalog` and `midiDifferences` (`src/authoring/complete.ts:106`) both use it. The result is `supported` =
    `noteOn`, `noteOff`, `controlChange`, `pitchBend` and `unsupported` = empty. The profile keeps its six kinds (FR-040).
- **FR-045** The pack's examples follow the existing rule, one file per supported kind (`src/authoring/examples.ts`):
  Profundum gets `action-midi-pitch_bend.json`, `-mod_wheel`, `-sustain_pedal`, `-aftertouch` and `-control_change`, and no
  file for `program_change`. Each validates with 0 errors, 0 warnings and 0 review items. A pack made from a snapshot without
  `midi` leaves these files out, as a pack without a presentation schema leaves out the presentation files today
  (`fittingExamples`, `src/authoring/examples.ts:101`). [Phase 8 SC-005]

### F. The authoring documents

- **FR-046** `FORMAT.md` changes in the same step as the schema and the rules. The texts name no plugin and no source file, as
  today. [roadmap outcome 3]
  - The field table: the new members, and the `play_events` rows that say "refused" today (:194-199).
  - One section with a worked example for each of the six actions, for the invented plugin of that document.
  - The timing table (:1196), "Ramp overlap" (:1286, with the count of controllers) and "MIDI scheduling" (:1295).
  - "Sounding" (:1237) and "Known start values" (:1243), with the pedal and the program change. It also says what holds
    when the pedal's last movements share one time and end with a lift (FR-038).
  - "Same time" (:1231) and "Waits and settling" (:1305): the `settleMs` on both sides of a `program_change`.
  - "Same time" also says that no order is promised between a controller movement and a note event on the same millisecond,
    how the pedal is then judged (FR-038), and advises a `wait`. The sentence that promises file order among MIDI actions no
    longer covers controllers (DS14).
  - A new paragraph "Controllers": what a target is; that every segment starts with all controllers at their defaults; that
    a preset may reset them, so every controller is at its default and the pedal up at a `load_preset` or a
    `program_change`; that the host returns them at the end of a run.
  - The rules table.
  - `AUTHORING.md` names `pedal_not_released` beside `note_past_segment_end` in constraint 7 (:94), and its catalog table
    explains the two new members.

### G. The engine

- **FR-047** The compiler turns the six actions into forms of FR-012 in the same list as the notes, so they are cut into
  pieces, moved by narration time and uploaded with them. A `program_change` takes part in the start-value pass: the pass
  replays it in file order beside the presets, so the start of a later ramp and every "before" value are read in the right
  state (`resolveStartValues`, `src/engine/start-values.ts`). [roadmap outcome 1; DS7]
- **FR-048** The execution log lists the sent controller and program entries of an action under `midi`, with type, controller
  or program, value, channel, `sample` and `absoluteSample`. The shape of note entries is unchanged. [plan §19.2]
- **FR-049** When an attempt is over, no controller is away from its default. Cleanup keeps its steps and its order.
  [roadmap outcome 2; plan §18]
  - **Aborted, paused or failed:** the step `notesReleased` now also covers the controllers. Its detail says how many notes
    and how many controllers its own `transport.panic` released. When the capture had already ended the take, the capture's
    panic returned them (`src/capture/controller.ts:691`), and the step counts 0 and 0. A failure of the step ends the
    session, as today.
  - **Completed:** cleanup does not run, and the log keeps every step at `not_applicable` (`emptyCleanupRecord`,
    `src/engine/execution-log.ts:138`). `capture.finish` sends the clear and the panic before the stop
    (`src/capture/controller.ts:328-329`), and that panic returns the controllers. Its list is in the reply and in the host
    log (FR-007).
  - **The host has died:** nothing is sent. The instance is gone with it.
  - **Programs:** every attempt, and every pass of the start values, begins with the verified reset, as today. It makes a new
    instance, so the program parameter is at its default then, and no program carries over to the next segment (DS7).
- **FR-050** Capture, narration, assembly and export do not change. The audible windows of a recording (`audibleIntervals`,
  `src/engine/pieces.ts`) still come from notes only. [Scope]

### H. Fixture, tests and checks

- **FR-051** The fixture plugin gains hidden parameters for pitch bend (default 0.5), modulation wheel, sustain pedal, channel
  pressure and a program parameter with 8 programs, and implements `IMidiMapping`. [roadmap outcome 1]
  - Wheel and pressure are not automatable, as in Profundum.
  - Controller 7 is mapped to the visible Gain, for DS4. Channel 15 maps nothing, for the refusals.
  - The program parameter has a unit of its own. The fixture overrides `getUnitByBus`, which its base class refuses
    (`extern/vst3sdk/public.sdk/source/vst/vsteditcontroller.h:321-325`): channels 0 to 14 of the event input return that
    unit, channel 15 returns `kResultFalse`.
  - A program sets Gain to a fixed value per program, in processor and controller, so that its effect on known values can be
    tested.
  - The component state does not change. So it does not hold the program, which is the harder case for FR-049.
- **FR-052** The committed snapshots change as listed here. A generated one is written by `krate-demo metadata` against a
  bundle that is already in the build tree, never by hand, and with a redirected profile, as in Phase 12
  (`specs/krate-demo-phase12/evidence/records/snapshots.md`). No plugin is built for it. Paths are under
  `tests/fixtures/demo-files/`. [FR-041]
  - `example/plugin-metadata.json` (the invented plugin, hand-written): gets the `midi` member.
  - `fixture-reference/plugin-metadata.json`: generated again from the new fixture.
  - `profundum/plugin-metadata-presentation.json`: generated again from the Profundum bundle of `build/krate-demo-probes`.
    The evidence record lists every difference from the old file. Only `midi` and `build` are expected.
  - `profundum/plugin-metadata.json`: **not changed.** Its hash is pinned, and it is now also the "snapshot made before this
    phase" of FR-034 and FR-045.
  - `seraphis/plugin-metadata.json` (added on 2026-12-27; Phase 18 committed it after this spec was written): generated again
    from the Seraphis bundle of `build/krate-demo-probes`, with its README. Seraphis has no MIDI mapping, so its `midi` member
    has two empty lists, none of the six actions is supported in its catalog, and its example folder gets no file. Without the
    new snapshot the CI step "metadata seraphis" would find a difference. Only `midi` and `build` are expected to differ.
  - The pinned report texts are written again (`npm run pin:reports`), because they print the snapshot's hash. Tests that pin
    the fixture's 2 parameters are updated to the new count with their meaning kept.
- **FR-053** Every new rule has an accepting and a rejecting fixture under `tests/fixtures/demo-files/rules/<rule>/`. Each
  extended rule gets an accepting and a rejecting case for controllers in the unit tests. [roadmap outcome 3]
- **FR-054** The existing checks stay green without a new exception: no AI, no plugin name in the application, no coordinate
  in a schema, the host's lint rules. Zero warnings from MSVC, `tsc` and `eslint`; clang-tidy on the changed files.
  [cross-cutting constraints]
- **FR-055** The host tests' in-process plugin (`host/tests/test_double_plugin.*`) gains three options. All are absent by
  default, so the default double stays the plugin without a mapping. [FR-001 to FR-004, FR-009]
  - A scripted `IMidiMapping` table, which can name an unknown and a read-only ParamID. A test can replace the table; the
    double can already report `kMidiCCAssignmentChanged` (`TestDoubleHandle::restart`).
  - A scripted `getUnitByBus` table. A program parameter needs no option: `TestDoubleParam` has the flags.
  - A record of the calling thread of each `getMidiControllerAssignment` and `getUnitByBus` call.
- **FR-056** `.github/workflows/demo-ci.yml` gets a step "host midi" in `native-windows` that runs
  `tests/host-real/host-midi.test.ts`, written like the steps beside it (:385, :399, :413, :427). That job names each file, so
  a new file never runs without a step. [definition of done]
- **FR-057** The Decisions log of `specs/Krate-demo-roadmap.md` gets an addition to Q15: Q15 covers parameter actions
  only, and a controller may be ramped whatever its target's flags are. The line says that this is a reading of Q15, taken
  under the user's blanket approval of 2026-12-25 and not a specific ruling, and that the user can still overrule it. [DS3]

FR-022 to FR-029 are not used.

---

## Success criteria

"Vitest" means `npm test` in `apps/krate-demo`. "Host gate" means `krate_demo_host_tests` through `tools/run-gate.js` with the
filter `~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]`. "HOST-REAL" means the opt-in suite
`vitest.host.config.ts` with the real host and the fixture from `build/krate-demo-probes`. Its cases of this phase open no
editor window and need no recorder. **The build stage runs them** and keeps the log as `evidence/records/host-real.log`; CI
runs them again (SC-021). Every criterion is for Windows.

- **SC-001 Exact delivery.** Host gate, `KrateDemoHost_DeliversControllers`. For block sizes 32, 256, 480 and 4096 at 44.1, 48
  and 96 kHz, a schedule with every kind of FR-005, at the first, a middle and the last sample of a block, reaches the
  fixture as exactly one point each: difference between scheduled and received sample 0, right ParamID. The value is exact for
  0, the default number and the largest number (0.0, the parameter's default, 1.0), and within 1e-9 of the SDK function's
  for every other number (one step of 14 bits is 6.1e-5). The two targets that are not automatable receive a stream of 20
  values. 0 mismatches, 0 dropped. The host log has one line per entry, and for one entry of each kind every field of FR-007
  is compared. [FR-005 to FR-007; roadmap outcome 1]
- **SC-002 Mapping.** Host gate, `KrateDemoHost_ReadsMidiMapping`. [FR-001 to FR-003, FR-011, FR-055]
  - Fixture: the reported mapping equals its table on channels 0 to 14 and is empty on channel 15. The programs are channels 0
    to 14 with count 8, and none on channel 15.
  - Double without a mapping: two empty lists, and it loads normally.
  - Double with one program parameter and no unit on any channel: that one on all 16 channels. With two program parameters and
    no unit: no programs.
  - Double whose table names an unknown and a read-only parameter: both are left out, and each is logged once.
  - Double: every recorded mapping and unit call was made on the UI thread, and there was at least one of each.
- **SC-003 Mapping changed.** Host gate, `KrateDemoHost_MappingChangeRepublished`: after the double has got a new table and
  reported the flag, the next upload is resolved by the new table, an entry uploaded before still reaches the old parameter,
  and `unhandled` does not contain the flag. [FR-004]
- **SC-004 Refusals.** Host gate, `KrateDemoHost_RefusesUnmappedControllers`, on the fixture. Refused with the error names of
  FR-005 and the path of the entry: each number one step outside its range, an unmapped controller, each of the four kinds on
  channel 15 (`programChange` included), and program 8 of 8. With `maxPointsPerBlock` 32, 31 points of Gain in one block, mixed
  from `param` and `controlChange` 7 entries, are accepted, and 32 are refused with `block_capacity_exceeded`. Nothing of a
  refused upload is applied. [FR-005, FR-006]
- **SC-005 Nothing left behind, host.** Host gate, `KrateDemoHost_ReturnsControllersOnEveryEnd`: with bend, wheel, pedal and
  pressure away from their defaults and a held note, each of three ends (panic, stop, panic followed by stop) delivers
  exactly one point per moved parameter with its exact default value, in the block of the note-offs. The reply lists all
  four; the stop after a panic lists none. When the reply arrives, the edit controller reads the default of each. With
  `tailBlocks` 0, `maxPointsPerBlock` 6 and a `param.set` of one of the four in the same block, that parameter gets the set
  value first and its default last, and the rest is the same. A controller already returned by the schedule is not sent
  again. [FR-009, FR-010; roadmap outcome 2]
- **SC-006 Audio thread.** Host gate: `KrateDemoHost_AudioThreadAllocatesNothing` runs on the double with the mapping and a
  program parameter (FR-055). Its schedule also has a pitch-bend ramp, a control change, a channel pressure and a program, and
  a panic comes while they are away from their defaults: 0 allocations inside the loop. The double received every controller
  and program point and one return point per moved parameter. [FR-009, FR-055]
- **SC-007 Expansion.** Vitest, `host-midi.test.ts`: for ramps of 10, 333 and 60000 ms at four block sizes, all values are
  whole and in range, every time is one of `rampPoints`, no two neighbours are equal except a last point that equals the one
  before it, and first and last point are exact. An upload that needs a kind the host does not declare is refused before a
  request is sent. [FR-012, FR-013]
- **SC-008 Existing files unchanged.** Before the first code change, the build stage stores under
  `specs/krate-demo-phase25/evidence/records/reports-before/`: a byte copy of every snapshot the tests use, and the report of
  every demo file under `tests/fixtures/demo-files/` and `authoring/examples/` against its snapshot. The folder
  `rules/midi_type_not_supported/` is left out, because FR-040 deletes it. [Non-goals; FR-034, FR-036; roadmap "Does NOT"]
  - A vitest case validates the same files against the **stored** snapshots. Every new report equals the stored one as a
    whole, with no member left out. This also proves that a snapshot without `midi` still works.
  - A second case validates them against the **new** snapshots of FR-052. Each report equals the first case's after removing
    exactly `snapshot.sha256` and `pluginBuild.bundleSha256` from both. So `valid`, `outline`, every finding, `reviewItems`
    and `conditionsNotChecked` are equal.
- **SC-009 Rules.** Vitest, `validator-rules.test.ts`, `validator-midi.test.ts` and `validator-quality-rules.test.ts`: all 60
  rules have their fixtures, and the three new ones and the five extended ones give the expected path. [FR-030, FR-032 to
  FR-037, FR-040, FR-053, FR-058, FR-059; DS12, DS13] Table cases cover:
  - the four causes of FR-034, the pedal through all three spellings of FR-017, and a return on another channel of the same
    target;
  - `settle_too_short`: a `set_parameter` at the same cursor time as a `program_change`, once before and once after it in the
    file, and 299 ms on each side, are refused; 300 ms on each side is accepted; a `controlChange` 299 ms after it, from a
    `play_events` that began earlier, is refused;
  - `too_many_simultaneous_changes`: four parameter changes and one bend in one window warn; three and one do not; two
    channels of one target count once;
  - a controller at rest (FR-036, FR-037): for `load_preset` and for `program_change`, a pedal that is down, a wheel away
    from its default and a `control_change` of 64 at 30 each give `transition_crosses_state_change` at the load or program
    change. With every target back at its default before it, also at the same time and earlier in the file, there is no
    finding. A return after it in the file at the same time is refused. An instant set of a non-automatable parameter with the
    wheel up gives none;
  - a ramp of a controller whose target is not automatable gives 0 errors, 0 warnings and 0 review items (FR-058);
  - the finding for a controller that moves a catalog parameter names that parameter and `set_parameter` (FR-034);
  - a controller movement on the same millisecond as a note-on or a note-off gives no finding for the coincidence (FR-059).
- **SC-010 Timeline.** Vitest, `timeline.test.ts`: a note with note-off at 1000 ms under a pedal released at 3000 ms and a
  release of 2000 ms sounds until exactly 5000 ms; a segment ending at 4999 ms gives `segment_not_ended`, one at 5000 ms does
  not. The same result with the note on channel 0 and the pedal on channel 1 when both channels have one target; with two
  separate targets the note sounds until 3000 ms. No hold point lies inside a controller ramp, before those 5000 ms, or in
  the `settleMs` after a `program_change`. With the same release of 2000 ms: a note-off at 1000 ms with the pedal going down
  at 1000 ms is held until the pedal goes up plus the release; a pedal pressed at 0, lifted and pressed again at 3000 ms,
  in either file order, does not end the hold at 3000 ms, and a note held by it sounds until the next lift plus the release.
  Pedal down at 0, note-off at 1000 ms, pressed and then lifted at 3000 ms in this file order, and no movement after it:
  no `pedal_not_released`; the note sounds until 6000 ms in a segment of 6000 ms, and until 5000 ms in one of 4000 ms,
  which gives `segment_not_ended`. In the other file order: `pedal_not_released` at the press, no `segment_not_ended`.
  [FR-031, FR-038, FR-039, FR-059]
- **SC-011 Snapshot and catalog.** [FR-041 to FR-044, FR-052]
  - HOST-REAL, `metadata-fixture.test.ts`: `krate-demo metadata` on the fixture writes the committed `midi` member, and the
    report has the two lines of FR-042 with the fixture's controllers and programs.
  - Vitest with the fake host: for a plugin without a mapping both lines say "none", and the member has two empty lists.
  - Vitest: the catalog of each snapshot of FR-052 validates against its schema and passes the completeness check;
    `midiEventTypes` is exactly the list of FR-044. `program_change` is unsupported in the catalog of each Profundum snapshot and
    supported in the fixture's (FR-043). The check finds each planted difference: a missing action, controller,
    program or event type, and a wrong `supported`.
  - For a snapshot without the member the six actions are unsupported, and the finding advises to run the command again. No
    ParamID is in the member or in the catalog.
- **SC-012 Documents.** Vitest, `format-doc.test.ts` and `authoring-doc.test.ts`: field table, timing table, rules table and
  constraint list equal the code; each of the 6 actions has a worked example that validates with 0 errors, 0 warnings and 0
  review items. [FR-046; roadmap outcome 3]
- **SC-013 Pack.** Vitest, `authoring-examples-profundum.test.ts` and `authoring-pack-profundum.test.ts`: exactly the five
  files of FR-045 are added. Against `plugin-metadata-presentation.json` each gives 0 / 0 / 0. Against the unchanged
  `plugin-metadata.json` each gives `midi_control_unavailable` with the advice to run `krate-demo metadata` again, and a pack
  made from that snapshot is written without them. An example file for `program_change` is refused for Profundum. [FR-034,
  FR-045, FR-052]
- **SC-014 Engine.** Vitest with the fake host. [FR-047 to FR-050]
  - A file with all six actions compiles into entries whose samples equal the resolver's times; the entries cross a piece
    boundary and move with added narration time; the log lists each entry and validates against its schema; the committed logs
    of older runs still validate.
  - A segment that has controllers and no note gives no audible interval.
  - `engine-cleanup.test.ts`, one row per outcome, with one note held and bend and pedal away from their defaults:

    | Outcome | Requests that release | Step `notesReleased` |
    |---|---|---|
    | aborted, paused, or a failed live action | `schedule.clear`, then `transport.panic`, whose reply lists both controllers | `ok`, 1 note and 2 controllers |
    | the capture ended the take | the capture's own panic, whose reply lists both; then the one of the step | `ok`, 0 and 0 |
    | completed | the panic of `capture.finish`, whose reply lists both; the stop after it lists none | `not_applicable` |
    | the host has died | none | `not_applicable` |
- **SC-015 End to end on the fixture.** HOST-REAL, new file `tests/host-real/host-midi.test.ts`. It drives the engine's
  compiler, start-value pass and pieces through the real adapter, without an editor and without a capture. [FR-014, FR-015,
  FR-047, FR-049, FR-056]
  - Case `SC-015 all six actions arrive at their samples`: a file with all six actions is compiled, uploaded and played. The
    applied samples in the host log equal the scheduled ones, all differences 0. A ramp of Gain after a `program_change` starts
    from that program's value within 1e-6. A `set_parameter` of Gain `settleMs` after a `program_change` holds in the edit
    controller and in the captured state.
  - Case `SC-015 a panic in the middle of a bend returns every controller`: `panic()` comes during a bend ramp, with wheel,
    pressure and pedal away from their defaults and a held note. The reply lists the note and the four controllers. Read
    **before** any stop or reset, the four parameters are exactly at their defaults. The `stop()` after it lists nothing more.
  - Case `SC-015 no program carries over`: after a segment with program 5 and the reset, the program parameter reads its
    default and the state equals the baseline hash. A second segment then starts with the default program and the default
    Gain.
  - No host process is left after any case.
- **SC-016 Contracts.** `npm run test:contracts`: valid and invalid fixtures for each changed schema of "Contracts"; the
  capability document of a host built before this phase stays valid; `host-protocol.lock.json` lists the same methods and
  notifications as before. [FR-005, FR-008, FR-010, FR-011, FR-016, DS11]
- **SC-017 Profundum.** Lane B25, hidden case `KrateDemoHostProfundum_Controllers`. [FR-001, FR-006, FR-010]
  - The mapping has pitch bend, CC 1, CC 64 and channel pressure on 16 channels with four targets. All four arrive at their
    samples. After the stop the edit controller reads 0.5, 0, 0 and 0 exactly.
  - The pedal, heard. 48 kHz, block 256, the plugin's default state, note 36 with velocity 100 on channel 0, on at frame 4800
    and off at frame 52800. Measured is the RMS of each channel over 4800 frames, with the constants the test file already has
    (`kAudibleRms` -60 dBFS, `kSilenceRms` -100 dBFS, `host/tests/profundum_test.cpp:83-84`). `tailSamples` is the plugin's
    own number (64870 in P1-07).

    | Run | Window starts at | Bar |
    |---|---|---|
    | no pedal | 52800 + `tailSamples` | at most -100 dBFS |
    | pedal down at frame 0, up at frame 144000 | 52800 + `tailSamples` (before the pedal goes up) | above -60 dBFS |
    | the same run | 144000 + `tailSamples` | at most -100 dBFS |
- **SC-018 A recorded run.** Lane W25, with two demo files for Profundum that the build stage has written and checked with 0
  errors and 0 warnings against `plugin-metadata-presentation.json`. [FR-048, FR-049; roadmap outcomes 1 and 2]
  - Before the runs, the two real-host cases that open an editor window pass: `presentation-fixture.test.ts` and the
    case 'spec B-13' of `host-real.test.ts`. The build stage leaves them out, and this phase changes the adapter they
    run through.
  - `evidence/w25-five-actions.json` uses all five supported actions. The run completes with 0 failed actions, its log lists
    the entries of all five. The host log has no return line of FR-010, because the file returned every controller itself.
  - `evidence/w25-abort.json` presses the pedal and pushes the wheel at 1000 ms, and returns both at 6000 ms. A note ends at
    1500 ms. The script aborts the run when the loop has passed 2000 ms. The cleanup has every step `ok`, and its detail
    counts 0 notes and 2 controllers.
- **SC-019 Clean build.** Lane B25: host, host tests, fixture and fixture tests compile from deleted object files with 0
  warnings; the system VST3 folders and `ProgramData\Krate Audio` have the same listing before and after. The static checks
  are part of the build stage and not of the lane: clang-tidy on the changed files, `npm run typecheck`, `npm run lint`,
  `npm run check:no-ai`, `npm run check:plugin-names` and the host's lint rules report nothing; their last lines are kept in
  `evidence/records/static-checks.log`. [FR-054]
- **SC-020 Timing.** Lane B25, last and alone, two runs of 60 s at 48 kHz and block 256. [FR-009]
  - `KrateDemoHost_RealtimePacingBound`, unchanged. It has no schedule, so it is a regression check only.
  - `KrateDemoHost_RealtimePacingWithControllers`, new: the same run with one pitch-bend entry in every block, so the work of
    FR-006 and FR-009 is measured.
  - The bars of both are those of P5-01 (`host/tests/pacing_test.cpp:51-54`): block-start lateness median at most 1 ms, 99th
    percentile at most 20 ms, maximum at most 50 ms, last block at most 50 ms; 0 blocks skipped, 11250 blocks.
- **SC-021 CI.** On the one roadmap pull request: `orchestrator-windows` and `native-windows` of `demo-ci.yml` are green. The
  log of `native-windows` names the host-gate cases of SC-001 to SC-006 and, in the step "host midi", the three case titles of
  SC-015. `build-windows` and `test-windows` of `ci.yml` stay green; this phase changes no plugin and no shared DSP code.
  [FR-056; definition of done]
- **SC-022 Decisions log.** The roadmap's Decisions log has the line of FR-057 under Q15, and it states all of: parameter
  actions only; a controller may be ramped; taken under the blanket approval of 2026-12-25; can be overruled. The compliance
  row quotes the line. [FR-057]
- **SC-023 Format text.** Vitest, `format-doc.test.ts`: `FORMAT.md` says that no order is promised between a controller
  movement and a note event on the same millisecond and advises a `wait`, and says that every controller is at its default
  and the pedal up at a `load_preset` and a `program_change`. [FR-046, FR-059]
- **SC-024 Indices and order.** Host gate. `KrateDemoHost_RunKeepsItsParameterIndices`: after the double has reported a
  longer parameter list in another order in the middle of a run, every point still has the ParamID and the value that
  were sent, the panic returns each moved controller once with its own default, and a controller of a new parameter is
  refused until the next start. `KrateDemoHost_StoppedProgramKeepsOrder`: with a capture after each step, a Gain, a
  program and a Gain set while stopped reach the fixture in that order, and the last capture holds the last Gain.
  [FR-020, FR-021]

---

## Lanes that need the user or the main loop

No agent runs any of these, and none is in a gate. Each is a script under `specs/krate-demo-phase25/evidence/` with an entry
in `evidence/lanes.md`. Exit codes: 0 passed, 1 a check failed, 2 a precondition is missing and nothing was started. Until its
record exists, a compliance row says `pending-lane`.

| Lane | Who | First | What is run | Record |
|---|---|---|---|---|
| B25 | main loop | Code committed; nothing else heavy running. The script checks that both install switches of `build/krate-demo-probes` are OFF. The user does nothing: nothing is installed | Listing of the system folders; clean, capped build of the four targets of SC-019; the warning check; the hidden Profundum case of SC-017 on the existing bundle of that tree, by path; the listing again; after an idle pause and alone, the two timing cases of SC-020 | `evidence/records/lane-b25/` (SC-017, SC-019, SC-020) |
| W25 | main loop, on the user's desktop, unattended | B25 passed for the current HEAD. **The user** unlocks the desktop, turns notifications off and leaves mouse and keyboard alone until it ends | Before the runs, the two real-host cases that open an editor window pass: `presentation-fixture.test.ts` and the case 'spec B-13' of `host-real.test.ts`. The build stage leaves them out, and this phase changes the adapter they run through. The two runs of SC-018, of `evidence/w25-five-actions.json` and `evidence/w25-abort.json`, with a real window and FFmpeg `ddagrab`; a check that no host process is left | `evidence/records/lane-w25/`: run records, execution logs, `result.json` (SC-018) |
| CI | **user** | The user opens the one roadmap pull request into `main` | the jobs of SC-021 | job log lines in `specs/krate-demo-phase25/compliance.md` |

Order: this phase's build stage, B25, W25, CI.

- **Phase 16 comes first.** Its lane B16 is valid only until something changes under `apps/krate-demo/host/` and other paths
  (`specs/krate-demo-phase16/evidence/lanes.md`, "Valid until"), and its later lanes check that record. This phase changes
  the host, so its build stage starts after Phase 16's lanes are closed.
- **Phase 17 is not built at the same time:** both phases change the fixture plugin.
- W25 records in a temporary project under `F:/tmp/`, never in a trial folder.

Not a lane: the HOST-REAL cases of SC-011 and SC-015. They use the demo host and the fixture only, open no window and install
nothing, so the build stage runs them, from `apps/krate-demo`, with `KRATE_DEMO_HOST_EXE` and `KRATE_DEMO_FIXTURE_VST3` set to
the files of `build/krate-demo-probes`: `npm run test:host -- tests/host-real/host-midi.test.ts
tests/host-real/metadata-fixture.test.ts`. The same holds for the two generated snapshots of FR-052.

Not needed, and why:

- A build of a plugin bundle, pluginval and `node tools/gen-screenshots.js`: no plugin source and no editor changes. The
  Profundum bundle of the phase tree is used as it is; B25 records its SHA-256.
- The CPU lane for plugins: no plugin's `process()` changes. If `node tools/affected-tests.js --timing --base <ref>` names a
  case all the same, the main loop runs it alone.
- An authoring trial with an LLM and voice files: no outcome of this phase needs them.

---

## Contracts

| Schema | Version and change | Written by | Read by, and where the version is checked |
|---|---|---|---|
| Demo file (`contracts/demo-file/demo-file.schema.json`) | stays 1; six new forms of the `midi` action. **`FORMAT.md` changes with it (FR-046)**, and the schema in the pack | the author, outside the application | the validation gate, `schemaVersion` |
| Host protocol (`contracts/host-protocol/`) | stays 1; four entry kinds in `schedule.upload`, error name `controller_not_mapped`, optional `midi` in `plugin.listParameters`, optional list of returned controllers in `transport.panic` and `process.stop`, a second allowed value of `midi` in `host.capabilities`, more list values in `host.ready`. No new method or notification | host | `src/host/client.ts`, `adapter.ts`; protocol version at `host.ready` |
| Metadata snapshot (`contracts/plugin-metadata/plugin-metadata.schema.json`) | stays 1; optional `midi` | `krate-demo metadata` | validator, pack, engine; `schemaVersion` |
| Catalog (`contracts/catalog/catalog.schema.json`) | stays 1; optional `midiControllers` and `midiPrograms`. The new values of `actions[].action` fit its pattern. `midiEventTypes` keeps its four allowed values (FR-044) | `export-pack` | the author; the completeness check, `schemaVersion` |
| Execution log (`contracts/execution/execution-log.schema.json`) | stays 1; a second item shape under `actions[].midi` | engine | reports and later phases, `schemaVersion` |
| MIDI pattern, validation report, Presentation API | unchanged | - | - |

Files written before this phase stay valid. An older application refuses the new members and actions, because every schema is
closed; no silent misreading is possible. `HOST_PROFILE` and the schema constants change together, held by
`host-profile.test.ts`.

## Safety

- **Loading.** Plugins are loaded by explicit path from a build tree, never from a system VST3 folder.
- **Settings.** Each host session has its own `APPDATA` and `USERPROFILE` in its session directory, as since Phase 5; C++
  cases use `tests/test_helpers/scoped_settings_dir.h`. No remembered zoom and no user setting is read or written.
- **Files.** Tests and lanes write projects to a temporary directory and records to this phase's `evidence/records/`.
- **Stopping.** The order stays: schedule cleared, notes and controllers released, capture stopped, processing stopped,
  presentation reset, editor closed, state reset. A host that does not answer is killed by the client's timeout.
- **Threads.** The plugin's mapping is asked on the UI thread only. The audio thread reads resolved entries and a set of
  fixed size.
- **Untrusted text.** The name of a controller comes from the plugin. It is length-checked and written as data.
- **Never touched by a test:** the installed plugins, system plug-in folders, `C:\ProgramData`, the user's settings and
  presets, the user's running hosts, any real MIDI device. The host opens no MIDI port.

## Edge cases

| Case | Behaviour |
|---|---|
| A demo file written before this phase | Same report, same schedule (SC-008) |
| A pack made from a snapshot without `midi` | Written as today, without the five new example files (FR-045) |
| A file with a new action read by an older application | `schema_violation` at the action |
| The snapshot has no `midi` member | The six actions are unsupported; the finding advises `krate-demo metadata` (FR-034) |
| The host is older than the application | Refused before the upload, with the reason (FR-013) |
| The plugin maps other controllers than the snapshot says | A changed build is refused before the run (`plugin_build_changed`), as today. A mapping that changed at run time gives `controller_not_mapped` from the host, and the attempt fails with that reason |
| Unknown controller or program | `midi_control_unavailable`, or `midi_value_out_of_range` with the count |
| Unknown parameter, preset, pattern or element name | Not touched by this phase; the existing rules stay |
| Controller mapped to a catalog parameter | Refused, with the parameter's name (DS4) |
| Ramp of a controller whose target is not automatable | Allowed (DS3). A ramp of such a catalog parameter with `set_parameter` stays refused (Q15) |
| Two channels or controllers with one target | One target for all rules (FR-032). A pedal on channel 1 holds a note of channel 0 when they share it (FR-038) |
| A parameter change, a controller movement or a note close to a `program_change` | `settle_too_short` within `settleMs` after it; before it for changes and movements. A note may sound across it, as across a `load_preset` (DS12) |
| A plugin whose state does not hold the program | The program is back at its default after every reset, because the reset makes a new instance (FR-049) |
| Two values for one target at the same time | Both are sent in file order at one sample; the last one counts |
| A preset is loaded or a program changed while a controller is away from its default or the pedal is down | Refused with `transition_crosses_state_change` (FR-036, DS13). A ramp that is running is refused too |
| A controller movement and a note event on the same millisecond | Accepted, no order promised. The pedal is judged by the worst case (FR-038, FR-059) |
| Very many events in one block | The host refuses the upload when one parameter gets more points than a block holds, as for parameters today |
| Pedal down when a run is aborted | Schedule cleared, notes and controllers released (FR-010), then the later steps |
| Plugin or host crashes or hangs during a run | As since Phase 10: the attempt ends with the reason, a hanging host is killed, and the next attempt starts a new process, whose controllers are at their defaults |
| Pedal down at the end of a segment whose narration is longer | Cannot happen in a valid file. Narration time is added only where no note sounds and no ramp runs (FR-038, FR-039) |
| More than four things move at once, some of them controllers | `too_many_simultaneous_changes` warns; each target counts like a parameter (FR-036) |
| A controller moves while no note sounds | No warning. `change_not_heard` judges parameter changes only: a wheel or a pedal is often moved before the note it is for |
| A segment shows a feature only with the wheel | `feature_not_demonstrated` may warn, because the wheel is no catalog parameter. It is a warning and does not block |
| Editor closed during the run, recorder not running, missing or wrong-sized voice file | Not touched by this phase; the behaviour of Phases 10, 9 and 14 stays |
| Plugin without an event input | `plugin_has_no_event_input`, as for every `midi` action today |

---

## Existing repo pieces

Paths without a prefix are under `apps/krate-demo/`.

| File | Today | This phase |
|---|---|---|
| `host/src/schedule.h`, `host/src/schedule.cpp:160-163` | kinds param, noteOn, noteOff, slate; refuses the two controller types | four kinds, resolved against the mapping (FR-005) |
| `host/src/plugin_session.h` (`DumpSnapshot`), `parameter_dump.h` | immutable snapshot for the IPC thread | mapping and programs (FR-003) |
| `host/src/component_handler.cpp:52` | names `kMidiCCAssignmentChanged`, does not handle it | handles it (FR-004) |
| `host/src/process_loop.cpp:1477` (`applyEntry`), :1670 (`releaseNotes`) | applies entries; releases notes on panic and stop | controller entries; return to default (FR-006, FR-010) |
| `host/src/note_tracker.h`, `capacity_ledger.cpp` | sounding notes; points per block | model for the tracker of FR-009; counts controller points |
| `host/src/host_methods.cpp:258`, :447 | capabilities; `plugin.listParameters` | FR-008, FR-011 |
| `src/host/midi.ts`, `protocol.ts`, `adapter.ts` | notes only | FR-012 to FR-015 |
| `src/host/transitions.ts` | `rampPointStep`, `rampPoints` | reused unchanged for DS9 |
| `src/validator/semantic-midi.ts` | ranges and pairing; both controller types refused | FR-030, FR-034 |
| `src/validator/timeline.ts` (`resolveSegment` :147, `timelineFindings` :287) | notes, transitions, clears, hold points | FR-031 to FR-039 |
| `src/validator/quality.ts:31-50` | counts distinct parameters that change in one window | counts controller targets too (FR-036) |
| `src/validator/rules.ts:103`, `types.ts:61`, `tables.ts`, `host-profile.ts:23` | 58 rules, 22 action kinds, authoring tables, host profile | FR-019, FR-040, FR-043 |
| `src/metadata/generate.ts` | dump session, join, snapshot, report | FR-041, FR-042 |
| `src/authoring/catalog.ts`, `complete.ts`, `examples.ts` | catalog, completeness, one example per supported kind | FR-044, FR-045 |
| `src/engine/compile.ts`, `start-values.ts`, `segment.ts`, `cleanup.ts` | MIDI forms, start values, log, cleanup | FR-047 to FR-049 |
| `authoring/FORMAT.md`, `authoring/AUTHORING.md` | the format and the author's guide | FR-046 |
| `src/capture/controller.ts:328`, :691 | panic at the end of a completed take, and when the capture ends one | unchanged; returns the controllers (FR-049) |
| `fixture-plugin/src/fixture_ids.h`, `fixture_controller.*`, `fixture_processor.cpp` | 2 parameters; records every point it receives | FR-051 |
| `host/tests/test_double_plugin.h`, `.cpp` | in-process plugin with scripted parameters; no mapping, no units | FR-055 |
| `host/tests/alloc_test.cpp:164`, `pacing_test.cpp`, `profundum_test.cpp` | allocation, timing and Profundum cases | SC-006, SC-020, SC-017 |
| `tests/fixtures/demo-files/` snapshots and pinned report texts; `tests/host-real/metadata-fixture.test.ts` | snapshots without `midi` | FR-052, SC-011 |
| `.github/workflows/demo-ci.yml:385-427` | one step per HOST-REAL file | FR-056 |
| `extern/vst3sdk/public.sdk/source/vst/utility/midiconvert.h:118`, :128 | number conversion of the SDK | used as it is (DS5) |
| `plugins/profundum/src/controller/controller.cpp:814-836` | maps CC 1, CC 64, channel pressure, pitch bend | read only |

## New components

| Module / file | Purpose |
|---|---|
| `host/src/midi_mapping.h`, `.cpp` | Asks the plugin for controllers and programs, on the UI thread (FR-001, FR-002) |
| `host/src/controller_tracker.h` | What was moved and is not back, on the audio thread; fixed size (FR-009) |
| `host/tests/midi_controller_test.cpp` | SC-001 to SC-005 |
| `tests/host-real/host-midi.test.ts` | SC-015 |
| `tests/fixtures/demo-files/rules/{pedal_not_released,midi_control_unavailable,controller_not_returned}/` | Rule fixtures (FR-053) |
| `authoring/examples/profundum/action-midi-*.json` (five files) | FR-045 |
| Fixtures under `contracts/` | SC-016 |
| `specs/krate-demo-phase25/evidence/`: `lane-b25-build.mjs`, `lane-w25.mjs`, `w25-five-actions.json`, `w25-abort.json`, `lanes.md`, `records/` | The lanes and their demo files |

The file names are proposals for the plan stage; the requirements are not.

## Clarifications

### Session 2026-12-26

All five answers are the options the spec recommended, taken under the user's blanket approval of 2026-12-25 ("Assume I use
all your recommend Answers"). They are not specific user rulings. Q1 is a reading of Q15 that the user can still overrule.

- Q1: Does Q15's refusal of ramps also cover a controller whose target is not automatable? Decision: A, no. Q15 covers
  parameter actions only, a controller may be ramped whatever its target's flags, DS3 stands, and the roadmap's Decisions
  log gets a line under Q15. [FR-057, FR-058, SC-001, SC-009, SC-022]
- Q2: May `control_change` move a catalog parameter? Decision: A, no. It is refused with the parameter's name and the advice
  to use `set_parameter`; DS4 stands. [FR-034, FR-043, FR-044, SC-009]
- Q3: Is `program_change` built in this phase although only the fixture has a program parameter? Decision: A, yes, as
  specified: the action, the `settleMs` rule on both sides, the start-value replay, the program lookup by unit and a fixture
  with 8 programs; every product catalog says not supported. [FR-002, FR-014, FR-016, FR-036, FR-043, FR-047, FR-051, SC-002,
  SC-009, SC-011, SC-013, SC-015]
- Q4: What happens at a `load_preset` or `program_change` while a controller is away from its default or a pedal is down?
  Decision: A, refuse it, as an extra trigger of `transition_crosses_state_change`. [FR-031, FR-036, FR-037, FR-038, FR-046,
  SC-009, SC-023]
- Q5: Which order holds between a controller movement and a note event on the same millisecond? Decision: A, none is
  promised. The checker accepts it and judges the pedal by the worst case (a note-off at the moment the pedal goes down is
  held; a pedal lifted and pressed at one time was never lifted), and `FORMAT.md` says so and advises a wait. [FR-038,
  FR-046, FR-059, SC-009, SC-010, SC-023]

Four more readings of the roadmap are decided above. They narrow no ruling and can be overruled: DS6 (aftertouch is channel
pressure), DS7 (program change is proved on the fixture only), DS8 (the pedal is an error, other controllers a warning) and
DS12 (`settleMs` on both sides of a program change).

## Review notes

Points of the first review that were not taken over as written:

- **"The reset leaves the program parameter at the last program" (DS7).** This is not so. `resetToKnownState` sends
  `state.apply` (`src/host/adapter.ts:304`, :363), and the host then makes "a fresh component and controller of the loaded
  class" (`host/src/plugin_session.h:68-70`) before it applies the state. A new instance has the default program, also when
  its state does not hold one. So no extra step sets the program back, and no plugin is declared unsupported. The missing
  requirement and test are added (FR-049, third case of SC-015).
- **"In a completed run the return comes from `process.stop`" (FR-049).** The return is the work of the panic that
  `capture.finish` sends before the stop (`src/capture/controller.ts:328-329`). `process.stop` then has nothing left to
  return. FR-049 and SC-014 say so.
- **SC-008, exceptions for the `allowed` list of the `midi` discriminator.** Not needed. No committed demo file has a
  `midi` action with a missing or unknown `action`, so the first comparison has no exception at all.
