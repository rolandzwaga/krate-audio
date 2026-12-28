# Feature Specification: Krate Demo Phase 7: The Demo File Format — Schema, Timeline Semantics and the Validator

**Spec slug:** `krate-demo-phase7`
**Roadmap:** `specs/Krate-demo-roadmap.md` → Phase 7 (lines 1063-1155: intro :1067-1070, components :1072-1138,
measurable outcomes :1140-1153, "Does NOT" :1155). Decisions log S1 (:51-54), S2 (:55-57), S3 (:58-59), S4 (:60-61),
Q7 (:75-76), Q8 (:77-79), Q15 (:94-96). Design decisions D5 (:383, "Segment-relative action times; segments in
sequence; a known entry state per segment ... Phase 7") and D11 (:389, "One file, `demo.json`, holds the actions and the
narration text as two linked sections ... Phase 7"). Technology table rows "Execution plan" (:430, "a versioned JSON
Schema under `apps/krate-demo/contracts/`") and "Validation" (:431). Research rows R20 to R22 (:475-477). Dependency
Graph: Phase 7 needs 4 and 6; Phases 8, 10, 12, 14 and 25 need 7. "Removed or Moved by Ruling" rows plan §5.3, §9.2,
§9.3, §9.5, §11 / Milestone 4, §16 and the last §11 check (:2071-2083). Plan Coverage Matrix rows §5.3 (:2200), §7.4
(:2212), §9.2 (:2217), §9.3 (:2218), §9.5 (:2220), §10 (:2221), §10.1 (:2222), §11 (:2223), §12.1 (:2225), §19.3
(:2238), add. §10.1 (:2269). Later phases that read what this phase defines: Phase 8 (:1166-1180, `FORMAT.md`, the
schema, the action types and limits in `catalog.json`), Phase 10 (:1281-1293, the engine takes "the validation result
bound to the file's hash, Phase 7"; failed actions follow the timeline chapter), Phase 12 (:1399-1428, presentation
actions in the file), Phase 14 (:1536-1544, estimated durations, gaps between segments and the capture markers "the
timeline chapter defines as safe to hold"), Phase 16 (:1624, `validate` prints the outline, every review flag and every
finding).
**Plan sections read in full** (`specs/ai_vst_demo_production_system_plan.md`): §5.3 (:219-229), §7.4 (:431-442), §7.5
(:444-480, `MidiEvent`), §9.1 to §9.5 (:521-585), §10 (:589-649, `DemoPlan`, `DemoSegment`, `DemoAction`), §10.1
(:651-662), §11 (:666-690), §12 to §12.3 (:694-744, `NarrationSegment`), §19 (:928-962); addendum §10 and §10.1
(:1709-1788; §10.1 is :1730-1788: the `show_filter_cutoff` example :1736-1773, its five actions :1741-1770, "the
same overall demonstration timeline" :1779, the four timing classes :1781-1786).
**Depends on:** Phase 4 (the project manifest, the `demo-file` and `validation-report` kinds, the part extractor, the
FR-100 gate, the CLI shell and its `validate` / `run` stubs) and Phase 6 (the metadata snapshot, its authoring view and
the named MIDI patterns: the validator's lookup tables). Phase 5's `src/host/transitions.ts` and `src/host/midi.ts` are
reused by the schedule compiler (Phase 5 DS3).
**Probe results read:** `specs/krate-demo/probes/results.md` P1-01 (:15-37, Profundum's class and tail), P1-05
(:142-166, parameter-to-visible delay below what the method resolves; uncertainty budget 138.42 ms, :161), P1-06
(:167-195, several points of one parameter in one block), P1-07 (:196-220, onsets 48 or 96 samples after the
scheduled sample; tail 64870 samples, and digital silence 64870 samples after each note-off, :208, :219), P1-11
(:326-345, preset load 418000 ns, provisional, :341), P1-12 (:346-374, Q15 held; every instant set of the
non-automatable 1001 makes the controller answer `restartComponent(kParamValuesChanged)`, :360-361, :373); `specs/krate-demo/decisions/hosting.md:199-213` (Q15 held).
**Earlier phase specs read:** `specs/krate-demo-phase4/spec.md` DS5 (:139-147), DS6 (:148-160), FR-019, FR-040,
FR-046 to FR-048 (:486-536), FR-100; `specs/krate-demo-phase5/spec.md` DS3 (:130-135), DS4 (:136-140), DS10
(:194-197), FR-033 to FR-036 (:411-436), FR-062 (:488), FR-066 (:517), FR-103 to FR-105 (:654-669);
`specs/krate-demo-phase6/spec.md` (the catalog: IDs, parameter types, `values`, `isAutomatable`, `isReadOnly`,
pages, features, presets, patterns); `specs/krate-demo/contracts/presentation-api.md` (versioning :78-124, identifier
grammar :141-158, element types and allowed actions :183-214, element metadata :216-254, operations :256-348).
**Status:** DRAFT. Specification only, no implementation. Krate Demo is a Windows application (user ruling 2026-12-15).
**Date:** 2026-12-18. Verified against `feat/krate-demo` at `817719021` (working tree clean).

---

## Overview

Phase 7 defines what an LLM writes and what the application accepts. Ruling S1 puts the LLM outside the application:
"All we need is a good specification of the input format and then an LLM can generate this" (roadmap :1161; the
ruling itself is the Decisions log, :51-54). This phase delivers that specification and enforces it (roadmap
:1069-1070).

It delivers six things:

1. **The demo file contract.** `demo-file.schema.json` version 1 describes one file, `demo.json`, with the actions
   and the narration as two linked sections (D11). It fixes one canonical name per action and rejects every other
   spelling with a message naming the canonical one.
2. **`FORMAT.md`.** The format specification, written for an LLM author and complete on its own. It includes the
   timeline chapter (plan §10.1, add. §10.1), which confirms D5 and defines the four timing classes. A test keeps it
   in step with the schema, the rule registry and the limits.
3. **The validator.** It runs the sixteen checks of plan §11 (the sixteenth in its S3 form), the eight
   machine-checkable constraints of plan §9.5, the addendum's element and action check, and static
   demonstration-quality warnings.
4. **The validation report.** Each finding carries a rule ID, a JSON path, the offending value, the allowed values
   and a fix hint, so the user can paste it back to the model. A plain-text rendering is pinned. The report records
   the hashes of the file, the snapshot and the plugin build.
5. **The gate (S4).** The engine's entry point takes only a validation result bound to the exact bytes it will
   replay, and to the run configuration and plugin facts it was validated under. `run` validates first and refuses a file with an error.
6. **The schedule compiler.** It turns a validated file into the host schedule in samples, through Phase 5's
   transition and MIDI modules.

The phase executes nothing (roadmap :1155). It starts no host and loads no plugin, in the gate or in any lane. It
does not export the pack (Phase 8), and it does not judge whether a claim is true (S3).

---

## Scope

**In scope** (roadmap :1072-1138)

- `apps/krate-demo/contracts/demo-file/demo-file.schema.json` (version 1), with its `node --test` fixtures.
- `apps/krate-demo/contracts/validation-report/validation-report.schema.json` (version 1), with its fixtures.
- `apps/krate-demo/authoring/FORMAT.md`, including the timeline chapter, the rule table, the limits table, the report
  description and worked examples, with a test that keeps it in step.
- The validator: `src/validator/` fills the `DemoFileValidator` stub (`src/validator/index.ts:1-7`).
- The rule registry and the limits table, both exported for Phase 8's `catalog.json` (roadmap :1169-1174).
- The validation report, its canonical JSON form and its plain-text rendering.
- The gate: a hash-bound validation result, the compile entry point that refuses anything else, and the `validate` and
  `run` CLI changes.
- The schedule compiler, reusing `src/host/transitions.ts` and `src/host/midi.ts`, and the pure failed-action rule
  `failureOutcome` (DS9) that Phase 10 applies.
- The project changes the format forces:
  - the segment-replay part gains the segment's `entry` member (Phase 4 DS6: "Phase 7 confirms these names or changes
    the part extractor ... in the same step");
  - a content check for the `validation-report` kind;
  - FR-100 additionally requires `valid: true`.
- A hand-written Profundum demo file kept as a validation fixture against the committed lane-P6 snapshot copy, with
  its mutation table.
- CI wiring for the new contract globs.

**Not in scope** (other phases, by the roadmap)

- Executing anything: the host session, wall-clock scheduling, capture, cleanup, retries and entry-state capture are
  Phase 10 (roadmap :1281-1293). Validating against a snapshot generated from a fresh plugin build is also not done
  here: the gate uses the committed lane-P6 snapshot copy, and the pack (Phase 8) exports the snapshot the author
  works from.
- The capture conditions of plan §11 check 14 that only a recording can show (the window is captured, audio is
  present, the recording completes): Phase 9's recorder verifications (roadmap :1251-1253).
- `export-pack`, `catalog.json`, `AUTHORING.md` and the authoring trial are Phase 8 (roadmap :1166-1180).
- Speaking the Presentation API, discovering and storing the schema, worked examples per presentation action and the
  timing-class chapter "in full" are Phase 12 (roadmap :1399-1428). Phase 7 defines the presentation rule and feeds it
  fixture schemas.
- Narration fitting, the narration script and voice import are Phase 14.
- `controlChange` and `pitchBend` are Phase 25: the host refuses them today (`host-capabilities.schema.json:51-52`).
- Every `demoType` beyond the short feature walkthrough of Q8 is Phase 22.

**Does NOT** (roadmap :1155): execute anything, export the pack, or judge whether a claim is true.

**Removed by ruling, and not built:**
- an approval step or approval record (S4; roadmap :2081-2082);
- any model call, speech service or MCP server (S1);
- any reading of the manual (S3): a manual anchor is checked for grammar only, never resolved.

---

## Decisions this spec makes (DS)

Each DS is the proposal the user's grill rules on. The roadmap leaves these choices to this spec: D5 is "proposed"
(:1105), and the vocabulary "picks one canonical name per action and either normalises or rejects the other
spelling, and documents which" (:1084-1085). The limits are "configured" (plan §11, §9.5). The grill should rule
explicitly on DS4, DS5, DS6, DS7, DS12, DS13, DS15 and DS17, the choices with a named alternative (the same list as
"Open questions" below). DS6 narrows a plan-listed form and is marked so.

- **DS1, contract form.** The schema is `apps/krate-demo/contracts/demo-file/demo-file.schema.json`, JSON Schema draft
  2020-12, with `$id` `urn:krate-demo:demo-file:v1`.
  - **Version.** `schemaVersion` is the integer const `1`. The plan prints `schemaVersion: string` (plan :595), but
    every repo contract uses an integer 1 (the Phase 6 snapshot, sidecar and pattern). A string `"1"` is refused as
    `schema_version_unsupported`.
  - **Validation.** The schema is validated with Ajv 8.20.0 (`apps/krate-demo/package.json:18`), `Ajv2020`, strict,
    `allErrors`. The option `discriminator: true` is set (verified in the installed
    `node_modules/ajv/dist/core.d.ts:35`; https://ajv.js.org/json-schema.html#discriminator, Ajv v8). Action variants
    are dispatched on `type`, and MIDI variants on `action`. The keyword requires `oneOf` branches with `const` tags
    and does not support `mapping` (same page).
  - **Closed objects.** Every object has `additionalProperties: false`, so an unknown member is an error, never
    ignored.
- **DS2, the canonical vocabulary.** One spelling per action. Every action is an object with `type`. The table below
  lists every member; `?` marks an optional one.

  | `type` | Members | Plan source |
  |---|---|---|
  | `set_parameter` | `parameterId`, `value`, `rampDurationMs?` (absent: an instant set) | plan :614-619 |
  | `sweep_parameter` | `parameterId`, `from`, `to`, `durationMs`, `halfCycles` | plan §7.4 sweep (:435-440); Phase 5 FR-103 |
  | `wait` | `durationMs` | plan :620-623 |
  | `midi` | `action`: `play_note` {`note`, `velocity`, `durationMs`, `channel?`}; `play_chord` {`notes[]`, `velocity`, `durationMs`, `channel?`}; `play_events` {`events[]`: the plan's `MidiEvent` with `timeMs` relative to the action}; `play_pattern` {`patternId`} | plan :624-627, :469-477; add. `play_note` (:1759-1765); roadmap :1081-1083 |
  | `load_preset` | `presetId` | plan :628-631 |
  | `select_page` | `pageId` | plan :632-635 |
  | `presentation` | `action`, `elementId` (absent only for the element-less actions), `arguments?` | plan :636-640; add. :1741-1770 |
  | `capture_marker` | `marker` | plan :641-644 |

  - **Hold** is `wait`.
  - **"Several parameters together"** is consecutive actions with no `wait` between them. They share the cursor time
    (DS4), and Phase 5's `together` form expands them on the same sample. Neither gets a type of its own: one
    spelling per meaning.
  - **Sweep** is its own type. A sweep cannot be spelled as one `set_parameter`, and listing its half-cycles as ramps
    would be a second spelling of the same motion only when written out by hand.
- **DS3, non-canonical spellings are rejected, never normalised.** Under S4 the person reading the file is the review,
  so the bytes replayed must mean exactly what they say. Each known alternative spelling is refused with the rule
  `noncanonical_name`, and the finding names the canonical form:

  | Written | Refused with a fix hint naming |
  |---|---|
  | `"type": "parameter"` (add. :1755) | `"type": "set_parameter"` |
  | `"args"` on a presentation action (plan :639) | `"arguments"` |
  | `midi` with `events` and no `action` (plan :624-627) | `"action": "play_events"` |
  | `"type": "note"`, `"chord"`, `"pattern"`, `"sequence"` | `"type": "midi"` with `play_note` / `play_chord` / `play_pattern` / `play_events` |
  | `"type": "hold"` / `"type": "sweep"` | `"type": "wait"` / `"type": "sweep_parameter"` |
  | a segment `description` (add. :1739) | `purpose` |

  A presentation action without `elementId` (plan :636-640) is refused by `schema_violation`. Its fix hint names
  `elementId`.
- **DS4, the timeline (confirms D5).**
  - **Cursor.** Each segment has its own cursor in integer milliseconds, starting at 0 at the segment's start. Times
    are segment-relative, never video-relative.
  - **Ordering.** Actions run in file order. Each action starts at the cursor. Only `wait` advances the cursor.
  - **Non-blocking effects.** Ramps, sweeps, notes and presentation transitions do not block the cursor; they run on
    while later actions start.
  - **Same time.** File order at one cursor time holds within each of two streams, and only there:
    - parameter actions (`set_parameter`, `sweep_parameter`, and entry sets) keep file order on one sample, because
      `expandTransitions` emits them in form order (`src/host/transitions.ts:134-167`) and Phase 5 FR-034 keeps the
      upload order of entries of one sample;
    - MIDI actions keep file order on one sample, because `expandMidi` sorts stably by sample only
      (`src/host/midi.ts:158-160`, "entries of one sample keep their form order").
    - A parameter change and a note on the same sample are **simultaneous**: the two lists are separate, the plugin
      receives both in one block, and no order between them is promised. An author who needs the note to hear the new
      value puts a `wait` between them. The compiler carries the two lists separately and never merges them by file
      order (FR-051).
  - **Requested durations (plan §7.4, :442).** `rampDurationMs`, a sweep's `durationMs` and a note's `durationMs` are
    requested automation and note durations, measured on the host's sample clock. Plugin-internal smoothing, a
    release tail and display lag are not part of them: the audible or visible change can lag the requested end
    (P1-05 measured the change-to-frame delay below its 138.42 ms uncertainty budget, results.md:161). An author who
    wants a change heard or seen settled follows it with a `wait`. `FORMAT.md` states this in the "waits and
    settling" subsection (FR-012).
  - **Sounding.** A note sounds from its note-on until its note-off **plus the release**. The release is the
    plugin's tail when the validation context's `pluginFacts.tailSamples` is supplied and finite (the host's
    `plugin.load` reply carries it, `src/host/protocol.ts:101`; VST3 `kInfiniteTail`,
    `extern/vst3sdk/pluginterfaces/vst/ivstaudioprocessor.h:168`, is not finite), converted to ms with `Math.ceil` at
    the run's sample rate. Otherwise it is `releaseAllowanceMs` (DS15), and `release_tail` is listed in the report's
    `conditionsNotChecked`. Profundum's measured tail is 64870 samples, 1351.5 ms at 48 kHz, and its output is digital
    silence that many samples after each note-off (P1-07, results.md:208, :219). This one definition is used by
    `holdable` (DS10), `change_not_heard` and `feature_not_demonstrated` (DS19) and `segment_not_ended` (below).
  - **Duration.** A segment's duration is the cursor after its last action, so a segment ends with a `wait`. Every
    effect must end at or before that time: a ramp's or sweep's end, every note-off (`note_past_segment_end`), and
    every note's release (`segment_not_ended`), because the next segment starts from its own entry state (DS5) and a
    per-segment recording would cut the release. **Ruled (Q4):** every release ends at or before the segment's final
    cursor, whatever gap follows before the next segment's `startTimeMs`; a note-off plus its release (DS4
    "Sounding") that lands after the final cursor is the error `segment_not_ended` (FR-026, SC-024).
  - **Samples.** Milliseconds become samples once, by `Math.round(ms · sampleRate / 1000)` of a non-negative value,
    which equals `llround` there (Phase 5 DS10; `msToSamples`, `src/host/transitions.ts:20-24`, refuses a negative
    time).
  - **Overlap.** Two transitions of the same parameter must not overlap. A transition may start on the millisecond the
    previous one ends. An instant set of a parameter while its ramp runs is a contradiction. Transitions of different
    parameters may overlap; they count toward the simultaneous-change limit (DS15).
  - **Ruled (Q3):** the implicit cursor stays: actions carry no time of their own, and neither a segment-relative
    `atMs` per action nor video-relative action times exist in version 1. The report's outline and text rendering
    make the resolved times visible instead (DS16, FR-046).
- **DS5, the entry state and segment independence (the "known entry state" of D5).** A segment may have an optional
  `entry` member: `{ "presetId"?, "parameters"?: [{ "parameterId", "value" }] }`.
  - **What a segment starts from.** The plugin's default state (Phase 5 `state.reset` recreates the instance, DS4),
    then the entry preset, then the entry parameter values. All of it is applied before capture starts and none of it
    is recorded.
  - **Nothing carries over between segments.** A segment's audio and video therefore depend only on the segment
    itself. That is what Phase 4's per-segment parts assume (DS6, :148-160) and what Phase 16 promises ("changing one
    segment re-records that segment only", roadmap :1651-1652).
  - **Part extractor.** The `segment-replay:<id>` part picks `id`, `entry`, `actions` (today `['id','actions']`,
    `src/project/parts.ts:73`).
  - **Who captures the state.** Phase 10 captures the entry state it applied (roadmap :1292).
  - **Ruled (Q6):** `entry` is optional, not required and not removed. A segment without `entry` starts from the
    plugin's default state; a segment with it has the entry preset and parameters applied off camera after the reset
    to defaults (FR-002, FR-051, SC-026).
- **DS6, a ramp's start value is resolved by the compiler from the file where the file can know it, and is read
  from the host at run time where it cannot. This keeps plan §7.4** ("Ramp a parameter from current value to target
  over N milliseconds", plan :437; the Plan Coverage Matrix gives Phase 7 the "representation and validation" of §7.4,
  roadmap :2212). The snapshot carries no preset parameter values (the lane-P6 snapshot's presets have only
  `category`, `description`, `id`, `name`, `tags`, `useCases`), so after a preset load the file cannot know a
  parameter's value. **Ruled (Q2): such a ramp is accepted, not refused.**
  - `set_parameter` with `rampDurationMs` starts from the parameter's value at that moment. That value is the
    **known start value**: the last value the segment's entry or actions gave the parameter, else the snapshot's
    `defaultNormalizedValue` when nothing since the segment's start has cleared the known values.
  - **What a parameter rests at.** After an instant set: its `value`. After a ramp: its target. After a sweep: `to`
    for an odd `halfCycles` and `from` for an even one, exactly as the expander leaves it
    (`src/host/transitions.ts:162`).
  - **What clears every known start value:** an entry preset, a `load_preset` action, and an instant set (entry or
    action) of a parameter whose snapshot entry has `isAutomatable: false`. The last is plugin-agnostic: a
    non-automatable parameter may re-point what the other parameters show and write. Profundum's Edit Target does
    exactly that ("it changes which endpoint the knobs show and write", `plugins/profundum/MANUAL.md:218-219`; the
    snapshot's `morph.edit_target` description says the same), and every set of it makes the controller answer
    `restartComponent(kParamValuesChanged)` (P1-12, results.md:360-361). Phase 5's adapter already drops every cached
    value on that flag (`src/host/transitions.ts:80-83`). Entry parameters apply in listed order, so the same rule
    holds inside an entry. A sidecar flag in Phase 6 metadata is not used: every non-automatable instant set clears.
  - **A ramp whose start is known** is compiled with the explicit numeric `from`.
  - **A ramp whose start was cleared** (and not re-set since) is compiled with no `from` and is marked run-time
    (`fromAtRunTime: true` on its `TransitionForm`). Phase 10 reads its start from the host at run time:
    `expandTransitions` already falls back to `ctx.current()` when `from` is absent
    (`src/host/transitions.ts:145`). No rule refuses it: `ramp_start_unknown` does not exist.
  - **The dry expansion** that `compile` returns (FR-051) uses a stand-in `current()` that returns the parameter's
    snapshot `defaultNormalizedValue`. It is used only for the dry expansion's sample positions and never enters the
    compiled schedule's data: a run-time ramp's compiled form stays without `from`.
  - **The window rule stays:** a transition still running when a known-value clearing action happens is refused
    (`transition_crosses_state_change`): a `load_preset`, or an instant set of a non-automatable parameter, while a
    ramp or sweep of any parameter runs.
  - `FORMAT.md` states the rule: a ramp after a preset load or a non-automatable set starts from the value the
    plugin has at that moment, and an author who wants a defined start sets the parameter instantly first (FR-012).
- **DS7, values.**
  - **Range.** `value`, `from` and `to` are normalized numbers in [0, 1] (the VST boundary, root `CLAUDE.md`).
  - **Stepped parameters.** For a parameter of type `discrete`, `enumerated` or `boolean` (Phase 6), the value must
    equal one step's `normalizedValue` within 1e-6. With no `values` list (more than 256 steps) it must equal
    `k / stepCount` within 1e-6 (`not_a_step_value`). The finding lists the steps by name and value.
  - **Ramps.** Ramps and sweeps are allowed only on `continuous` parameters (`ramp_on_stepped_parameter`) that are
    automatable (`ramp_not_automatable`, Q15). An instant set of a non-automatable parameter is accepted (Q15; P1-12;
    Phase 5 FR-036). A set of a read-only parameter is refused (`parameter_read_only`).
  - **Ruled (Q8):** a stepped parameter's `value` is the normalized number only. A step's name as `value` is not
    accepted (one spelling per value): a string is refused by `schema_violation` (the schema types `value` as a number),
    a number within 1e-6 of a step is accepted, and any other number is `not_a_step_value` with every step listed by name
    and value in the finding (FR-023, SC-028); over 32 steps the list is cut to the 8 nearest by value plus a count
    of the rest (plan §13 decision 3).
- **DS8, the four timing classes (add. §10.1, :1781-1786).** Every action type has one fixed class:

  | Class | Actions | Meaning |
  |---|---|---|
  | Fixed scheduled time | `set_parameter`, `sweep_parameter`, `midi` | Placed on its exact sample by the host's schedule; never delayed |
  | Must complete before the next action | `load_preset`, `select_page`; `presentation` `select`, `open`, `close`, `expand`, `collapse`, `scroll_to`, `show_tooltip`, `hide_tooltip`, `reset_presentation_state` | The settle rule below (`settle_too_short`). At run time, an action not complete by then is a failed action (DS9) |
  | Concurrent | `presentation` `highlight`, `clear_highlight`, `clear_all_highlights` | Runs alongside later actions; does not need the settle gap |
  | Delayable until a visual transition completes | `capture_marker` | Its effective time is the later of its cursor time and the completion of the preceding must-complete action. It changes no sound, so a delay is harmless |

  - **The settle rule, as a cursor difference.** For a must-complete action at cursor time `t`, the first later action
    in the same segment that is **fixed-time or must-complete** must have cursor time `>= t + settleMs`. A `wait` is
    not an action for this rule (it only moves the cursor); a `capture_marker` is exempt (it is delayable by
    definition); a concurrent-class action is exempt (it runs alongside, and presentation actions run in order on the
    plugin's UI thread). So `load_preset, wait 300, play_note` is accepted, `load_preset, wait 299, play_note` is
    `settle_too_short`, and `load_preset, highlight` is accepted (no `settle_too_short`).
  - **Settle time.** `settleMs` defaults to 300 ms. It is above P1-05's 138.42 ms uncertainty budget (results.md:161)
    and the provisional 418 µs preset load (P1-11).
  - **One timeline.** Presentation actions are on the same timeline as parameters, MIDI and markers (add. :1779).
- **DS9, failed actions (plan §10.1 "how failed actions affect the rest of the run").** This is the rule the timeline
  chapter states for Phase 10 (roadmap :1293):
  - the segment stops at the failed action, and its later actions do not run;
  - cleanup releases every note and resets the presentation state;
  - the segment's recordings are not usable;
  - later segments still run, because each starts from its own entry state (DS5);
  - the run ends `failed`, naming each failed action by its JSON path in the finding form of DS16.
  - **The rule as code.** This phase ships it as a pure function, `failureOutcome(compiled, failedActionPaths)` in
    `src/engine/failure.ts` (FR-054), so the rule is tested now and Phase 10 applies it rather than re-deriving it.
    For each segment it returns whether the segment runs and, for a failed one, the last attempted action index
    (the failed action) and the indices not run; the cleanup set (`releaseNotes: true`,
    `resetPresentationState: true`); per segment `recordingUsable`; and the run status (`failed` when any path is
    given, else `completed`) with one DS16-form finding (`ruleId` `action_failed`, the action's JSON Pointer) per
    failed action. Under the other reading ("the run stops") later segments would be marked not run; SC-005 row (6)
    tells the two apart. `action_failed` is a run-time rule ID: the validator never emits it, so it is not in the
    validator's registry (FR-033); `FORMAT.md`'s failed-actions subsection names it.
- **DS10, capture markers.**
  - **Form.** `capture_marker` `{ "marker": "<id>" }` names a point. The ID uses the demo ID grammar of DS12 and is
    unique within its segment (`duplicate_marker`). Phase 9 stores each marker with its video time and sample time
    (roadmap :1256).
  - **Safe to hold.** The validator computes, for each marker, whether it is safe to hold. It is when, at the marker's
    time, no note sounds (DS4 "Sounding": note-off plus the release), no transition runs and no must-complete action is
    settling. A marker 10 ms after a note-off is therefore not holdable; one after the release is. The report lists every marker
    with `holdable: true|false`. These are the markers "the timeline chapter defines as safe to hold" that Phase 14 may
    extend to fit narration (roadmap :1542-1543). Authors do not declare holdability.
  - **Narration mapping.** A narration segment maps to its demo segment's start (DS12). Markers do not move narration
    in version 1.
- **DS11, placing segments on the video timeline.**
  - `startTimeMs` is required on every segment (the plan makes it optional, :608; the roadmap lists it, :1076). It is
    the segment's position in the video, the `timeline` part (Phase 4 DS6).
  - Segments are listed in start order (`segments_out_of_order`), and each starts at or after the previous segment's
    end (`segments_overlap`). The first starts at 0 or later.
  - A gap between segments is allowed: Phase 14 uses the gaps to fit narration (roadmap :1542).
  - The run's duration is the last segment's start plus its duration. A run that differs from `targetDurationMs` by
    more than 25 % gives a warning (`run_differs_from_target`).
- **DS12, identifiers, narration and references.**
  - **Demo IDs** (segment, narration and marker IDs) match `^[a-z][a-z0-9]*(?:[_-][a-z0-9]+)*$`, are at most 48
    characters, and are not a Windows reserved device name (`unsafe_key`). This is a subset of Phase 4's key grammar
    (`src/project/keys.ts:3-9`, FR-019), so a narration ID is safe as `voice/<id>.wav` (Phase 4 DS5). Segment IDs are
    unique among segments and narration IDs among narration entries, ignoring case (`duplicate_id`).
  - **Catalog references** (`parameterId`, `presetId`, `pageId`, `featureIds[]`, `patternId`) use Phase 6's catalog
    ID grammar and must name an entry of that kind.
  - **Narration** (plan §12.1) has `id`, `demoSegmentId`, `text`, `estimatedDurationMs`, `pronunciationHints?` (term →
    spoken form), `deliveryNotes?`, `references?`, `needsReview?` (`{ "reason" }`).
    - `estimatedDurationMs` is required, though the plan marks it optional. Phase 14 plans with "the file's
      estimated durations" (roadmap :1536-1537).
    - Segments and narration are one-to-one. Each segment's `narrationSegmentId` names a narration entry whose
      `demoSegmentId` names that segment (`unknown_narration_segment`, `unknown_demo_segment`,
      `narration_link_mismatch`).
  - **References.** A reference is `{ "catalog": "<catalog id>" }` or `{ "manual": "<anchor>" }`. The two forms keep a
    catalog ID and a manual anchor apart, because their grammars overlap. A catalog reference must resolve
    (`unknown_reference`). A manual anchor is checked against Phase 6's anchor grammar only; it is never resolved
    (S3). The segment's `documentationReferences` (plan :607, a `string[]`) uses the same object form. A bare string
    is refused by `schema_violation`, with a fix hint naming both forms.
  - **Top level.** `pluginVersion` is required (plan :597 makes it optional): check 2 of plan §11 needs it.
  - **Ruled (Q7):** every segment has exactly one narration entry; `estimatedDurationMs` is required; `text` is
    non-empty (`minLength` 1 stated in the schema, `schema_violation` for an empty or absent `text`); there is no
    listening-only segment in version 1 (FR-005, SC-027).
- **DS13, what the host supports (plan §11 check 9).**
  - **Host profile.** `src/validator/host-profile.ts` is a constant mirroring the host protocol's capability consts:
    MIDI `noteOn` and `noteOff` supported, `controlChange` and `pitchBend` not supported
    (`host-capabilities.schema.json:51-52`); the six discrete sample rates 44100, 48000, 88200, 96000, 176400 and
    192000 (:55, a `const` list, not a range); block size 32 to 4096 (:61-62, a range); presentation rung 1. A test
    asserts equality with the schema (the sample-rate array element for element).
  - **Run configuration.** The run's sample rate must be a member of that list, and its block size within the range
    (`run_configuration_unsupported`): 50000 Hz is refused, 88200 Hz accepted.
  - **`select_page`.** Under host protocol v1 it is refused as `action_not_supported`: no page method exists until
    Phase 12. Its `pageId` is still resolved (`unknown_page`).
  - **`presentation`.** It is refused as `presentation_unavailable` when the validation context carries no
    presentation schema. In Phase 7 `validate` passes none; Profundum has none (Phase 3 P3-07).
  - **When a presentation schema is supplied** (unit fixtures now, Phase 12 later), it must be a
    `get_presentation_schema` response of API major 1, and each element and action is checked against it:
    - `unknown_element`;
    - `unsupported_action` (the action is not in the element's allowed actions, `presentation-api.md:183-214`);
    - `invalid_action_arguments`: only `highlight` takes `arguments`, with `style` one of the schema's
      `highlightStyles` and `durationMs` 1 to 600000 (`perform-presentation-action.schema.json:12`, :27).
  - **Presentation action enum.** It is the ten contract actions (`common.schema.json:36`) plus
    `clear_all_highlights` and `reset_presentation_state`, which name no element. Phase 12 proposes the two
    element-less ones (roadmap :1422-1424); they are in the version 1 enum now so Phase 12 does not need a version 2.
  - **Alternative for the grill:** leave the two element-less actions out until Phase 12 confirms them.
- **DS14, plugin identity and version (plan §11 check 2).**
  - `pluginId` must equal the snapshot's `plugin.id` (`plugin_mismatch`).
  - `pluginVersion` and the build's version are compared as dotted integers (Profundum: `1.1.3.1`).
  - A different first component, or a file version newer than the build, is refused (`plugin_version_incompatible`).
    The finding names both versions.
  - Any other difference is a warning (`plugin_version_differs`).
- **DS15, the configured limits.** One constant table, `src/validator/limits.ts`. It is recorded in every report,
  printed in `FORMAT.md` (the sync test compares them) and exported for Phase 8's catalog (roadmap :1173-1174).
  Proposed values:

  | Limit | Value |
  |---|---|
  | File size | 1 MiB |
  | Segments | 1 to 64 |
  | Actions per segment | at most 512 |
  | `targetDurationMs` | 1000 to 600000 |
  | Segment duration | 1000 to 120000 ms |
  | Run duration | at most 600000 ms |
  | `wait.durationMs` | 1 to 60000 |
  | `rampDurationMs` | 10 to 60000 (absent = instant; 0 is refused) |
  | Sweep `durationMs` | 100 to 60000; `halfCycles` 1 to 64 |
  | Note `durationMs` | 10 to 60000 |
  | Chord notes | 1 to 16 |
  | `play_events` events | at most 4096 |
  | `settleMs` | 300 |
  | Simultaneous changes | more than 4 distinct parameters changed (an instant set, or a ramp or sweep running) within any 500 ms window is a **warning** (`too_many_simultaneous_changes`, Q5), never an error |
  | `audibleWindowMs` (quality warnings) | 1000 |
  | `releaseAllowanceMs` (a note's release when the plugin's tail is not supplied, DS4 "Sounding") | 2000 (Profundum's measured tail is 1351.5 ms at 48 kHz, P1-07) |
  | `run_differs_from_target` threshold | 25 % |
  | Text bounds | `title` 128; `purpose` 512; narration `text` 1 to 2000; `pronunciationHints` at most 32 entries (key 64, value 128); `deliveryNotes` 512; `references` at most 16; `needsReview.reason` 512 |
  | Markers per segment | at most 64 |
  | Findings listed in a report | 200, plus a count of the rest |

  The file size limit is `file_too_large` (checked on the bytes, before parsing); duration limits are
  `duration_out_of_limits`; count and length limits are `schema_violation` (the schema carries them). Entry sets are not counted toward simultaneous changes: they are not recorded.
- **DS16, the report.**
  - **Contract.** `apps/krate-demo/contracts/validation-report/validation-report.schema.json`, `$id`
    `urn:krate-demo:validation-report:v1`, `schemaVersion` 1. It is written as canonical JSON
    (`src/project/canonical.ts:6`), carries no timestamp, and the same inputs give the same bytes.
  - **Members:**
    - `valid`;
    - `demoFile` {`sha256`, `bytes`};
    - `snapshot` {`sha256`, `pluginId`, `pluginVersion`};
    - `pluginBuild` {`pluginVersion`, `bundleSha256`};
    - `limits`;
    - `runConfiguration`;
    - `outline`: per segment `id`, `title`, `purpose`, `startTimeMs`, `durationMs`, its `actions` (every action in
      file order, each with its JSON Pointer `path`, its `type` and `action` where it has one, its resolved cursor
      time `atMs` and, for a transition, a note, a chord or a pattern, its end time `endMs`; Q3), its markers with
      `atMs` and `holdable`, and its `shots`: the `description` of each `shots[]` entry whose `segmentId` names that segment, in
      file order (roadmap :1094-1095: "Carried and shown in reports");
    - `findings`;
    - `reviewItems`;
    - `conditionsNotChecked`.
  - **A finding** is `{ruleId, severity: "error"|"warning"|"review", path, value, allowed, fixHint, message}`:
    - `path` is an RFC 6901 JSON Pointer into the file. A whole-file finding (`file_too_large`, `not_json`) carries
      the root pointer `""`; it concerns a file that did not parse, so it is exempt from "resolves in the file"
      (SC-006), and those two rule IDs are the whole exemption list;
    - `value` is the offending value, or absent for a missing member;
    - `allowed` is a range `{min, max}`, a list, or a description. A list over 32 entries is cut to the 8 nearest by
      edit distance plus a count of the rest.
  - **Run order.** The checks run in FR-021's order. Schema errors (from Ajv's `ErrorObject`: `keyword`,
    `instancePath`, `params`, `message`; https://ajv.js.org/api.html#error-objects, Ajv v8) are collected before the
    semantic rules, which then run on each element that is structurally valid, so one structural error does not hide
    the file's other problems.
  - **Report order (one total order).** Findings are sorted by: (1) the phase that produced them, in the order
    bytes (`file_too_large`, `not_json`), version, schema, semantic, quality; (2) the JSON Pointer, compared token by
    token, array indices numerically, a prefix before its extensions; (3) the rule ID. The 200-finding cap (DS15) is
    applied after this sort, so the kept findings are the first 200 in this order. `reviewItems` are a separate list,
    sorted by path, and are not capped.
  - **Text rendering.** `renderReportText(report)` produces the plain-text form: one block per finding (rule ID,
    path, value, allowed, fix hint), the review items, then the outline with each segment's actions (resolved cursor
    time, and the end time where there is one), markers and shots. It is
    pinned per fixture.
  - `valid` is true exactly when no finding has severity `error`.
- **DS17, the gate and the compile entry point.**
  - **The bound result.** `validateDemo(bytes, context)` returns a `ValidationResult`. Only when it has no error does
    it also return a `ValidatedDemo`, an opaque object that a module-private `WeakSet` records as issued. It is bound
    to the SHA-256 of the exact bytes and of the snapshot, to the `runConfiguration` and the `pluginFacts` of the
    validation context (Q1), and it carries the parsed snapshot it was validated against. `compile` resolves every catalog ID from that copy only and never reads a snapshot from disk, so the
    compiled form always agrees with the validation. A snapshot changed on disk after validation makes the project's
    validation report not current (Phase 4 currency; the `validation-report` kind lists `plugin-metadata` as an input,
    `src/project/kinds.ts:65-71`), and FR-100 then refuses replay records.
  - **The entry point.** `ExecutionEngine.compile(validated, { demoFilePath, sampleRate, blockSize })` is the engine's
    entry point that Phase 10 builds on. It refuses:
    - `not_validated` for an object the validator did not issue;
    - `demo_file_changed` when the file's bytes at `demoFilePath` hash differently;
    - `run_configuration_changed` when `sampleRate` or `blockSize` in the options differ from the `runConfiguration`
      the `ValidatedDemo` was validated under (Q1).
    It parses only the re-read bytes it has just hashed.
  - **Phase 10's re-validation (Q1).** `validate <projectDir>` has no loaded plugin, so it judges with the default
    run configuration (48000 Hz, block 256) and no `pluginFacts`, and lists `release_tail` in
    `conditionsNotChecked`. Phase 10 re-runs `validateDemo` with the run's configuration and the loaded plugin's
    `pluginFacts` (buses and tail from `plugin.load`, `src/host/protocol.ts:101`) before `compile`, and compiles
    with the `ValidatedDemo` that call issues. `run` can therefore refuse a file `validate` accepted, when the
    real tail outlasts a segment (`segment_not_ended`) or a bus rule fails. This phase ships the binding and the
    refusal (FR-055); Phase 10 ships the call.
  - **`validate <projectDir>`** reads `demo.json`.
    - It requires current `plugin-metadata` and `plugin-build` records; otherwise it refuses, naming
      `krate-demo metadata`.
    - It records `demo-file`, then writes and records `validation/validation-report.json`, then prints the text
      rendering.
    - Exit codes: 0 valid; 1 errors or refusal; 2 usage.
  - **`run <projectDir>`** validates the bytes in memory and writes nothing. On an error it prints the report and exits
    1, with no host started. On success it prints `krate-demo run: replay not implemented yet (roadmap Phase 10)` and
    exits 3. This keeps the S4 gate in front of `run` from now on (roadmap :1136-1137). `src/cli/run-gate.ts`
    reaches no host-starting code: its transitive imports include none of `src/host/launcher.ts`,
    `src/host/client.ts`, `src/host/adapter.ts`.
  - **Alternative for the grill:** keep `run` a pure stub until Phase 10.
- **DS18, `FORMAT.md` and its sync test.**
  - **Contents.**
    - a field reference table (path, type, required, allowed values, where valid names come from);
    - one section per action, with a worked example;
    - the timeline chapter (DS4 to DS11);
    - the rule table (rule ID, severity, what triggers it, how to fix it). It carries no plan §11 or §9.5 column:
      those point into an internal planning document the author never sees, so the mapping stays in `rules.ts` and
      this spec (FR-033);
    - the limits table;
    - the report: what it looks like and how to act on it.
  - **Examples.** Every fenced `json` block marked `<!-- example -->` is an example, and every example validates
    with 0 errors against a neutral example snapshot (`tests/fixtures/demo-files/example/`, a fictional plugin
    `example_synth`), as roadmap :1152 states literally ("every example in `FORMAT.md` validates").
  - **Report illustrations.** A file fragment that shows what a rule refuses is not an example. It sits in a
    "Report illustrations" section of its own, fenced `json` and marked `<!-- illustration: <ruleId> -->`, and the
    sync test checks that it yields exactly that rule among its errors. Illustrations are limited to rules whose
    rule fixture needs no `context.json` (FR-070), so they too run against the neutral example snapshot alone; the
    sync test asserts that list.
  - **Neutral by construction.** `FORMAT.md` names no Krate plugin (`tools/lint-demo-plugin-names.js:9-12` scans
    `authoring/`) and refers to no source file (roadmap :1101-1102).
- **DS19, the demonstration-quality warnings (plan §9.3, §19.3).** They are static and never block.
  - `feature_not_demonstrated`: a segment names a feature in `featureIds`, but its actions change none of the
    feature's `relatedParameterIds`, or no note sounds within `audibleWindowMs` of any such change.
  - `change_not_heard`: a parameter change (instant, or a ramp's span) with no note sounding (DS4 "Sounding") within
    `audibleWindowMs` before or after it.
  - `narration_overruns_segment`: `estimatedDurationMs` exceeds the time from the segment's start to the next
    segment's start (for the last segment, its duration).

---

## Existing repo pieces (verified 2026-12-18 at `817719021`)

| File | Lines | What it is | Phase 7 |
|---|---|---|---|
| `apps/krate-demo/src/validator/index.ts` | 1-7 | `DemoFileValidator { component: 'validator' }`, "Built in Phase 7" | Changed: gains `validate`, `tables` (FR-040) |
| `apps/krate-demo/src/engine/index.ts` | 1-7 | `ExecutionEngine { component: 'engine' }`, Phase 10 | Changed: gains `compile` (FR-051), and `failure.ts` adds the pure `failureOutcome` (FR-054); the rest stays Phase 10's |
| `apps/krate-demo/tests/unit/interfaces.test.ts` | 32-33, 82-85 | Asserts the two interfaces are stub-only | Changed: asserts the new members |
| `apps/krate-demo/src/host/transitions.ts` | 8-13, 20-24, 26-49, 80-83, 106-169 (sweep rest :162) | `TransitionForm`, `msToSamples` (`Math.round`, ms ≥ 0), `rampPointStep` / `rampPoints` (PD7), `CurrentValueCache.onHostEvent` (drops all on `kParamValuesChanged`), `expandTransitions` (cursor advanced by `hold` only; throws `ramp_not_automatable`) | Reused unchanged by the compiler (Phase 5 DS3) |
| `apps/krate-demo/src/host/midi.ts` | 8-22, 138-161 (stable sort :158-160) | `MidiEvent`, `MidiForm`, `expandMidi` (`missing_note_off`, `value_out_of_range`, `unsupported_event_type`) | Reused unchanged |
| `apps/krate-demo/src/host/types.ts` | 16, 55, 148-164, 170-181 | `ParameterIdMap`, `ScheduleItem`, `PluginInfo` (`buses.audioOutputs`, `buses.eventInputs`; no tail), `HostCapabilities` | Read (types) |
| `apps/krate-demo/src/host/protocol.ts` | 90-109 (`tailSamples` :101) | `WirePluginLoadResult`, which carries the plugin's tail as a decimal string | Read: the source of `pluginFacts.tailSamples` (DS4 "Sounding") |
| `apps/krate-demo/contracts/host-protocol/host-capabilities.schema.json` | 51-62 | MIDI consts, sample rates, block sizes | Read; mirrored by the host profile (DS13) |
| `apps/krate-demo/contracts/presentation/common.schema.json` | 5, 36, 51 | `elementId` grammar, the ten `actionType`s, `errorCode`s | Read; `$ref`'d by the demo-file schema |
| `apps/krate-demo/contracts/presentation/perform-presentation-action.schema.json` | 12, 27 | `arguments` (`style`, `durationMs` 1..600000; only `highlight`) | Read; the rule of DS13 |
| `apps/krate-demo/contracts/presentation/get-presentation-schema.schema.json` | whole | The discovered-schema response | Read; validates a supplied presentation schema |
| `apps/krate-demo/src/metadata/snapshot.ts` | 60-75 | `readSnapshot` (version check, `snapshot_invalid`) | Reused |
| `apps/krate-demo/src/metadata/schemas.ts` | 1-30 | The Ajv2020 loader idiom (`SCHEMA_FILES`, compile by `$id`) | The pattern for the validator's loader |
| `apps/krate-demo/src/metadata/patterns.ts` | 17-23, 137 | `LoadedPatterns`, `DEFAULT_PATTERN_DIR`, `loadPatterns` | Read; patterns also ride the snapshot's authoring view |
| `apps/krate-demo/src/project/parts.ts` | 60-82 (`pick` at :73), 162-188 | `partFingerprint`; `checkProvenanceBounds` | Changed at :73 (DS5); `checkProvenanceBounds` reused |
| `apps/krate-demo/src/project/kinds.ts` | 50, 65-71 | `demo-file` at `demo.json`; `validation-report` at `validation/validation-report.json` with inputs demo-file, plugin-metadata, plugin-build | Read; unchanged |
| `apps/krate-demo/src/project/record.ts` | 228-239, 268-287 | `checkDemoFile` (provenance bounds); `checkGate` (FR-100: currency and demo-file hash only) | Changed: a content check for `validation-report`; `checkGate` also requires `valid: true` (FR-062) |
| `apps/krate-demo/src/project/keys.ts` | 3-9 | `KEY_PATTERN`, `isSafeKey` | Reused for `unsafe_key` |
| `apps/krate-demo/src/project/canonical.ts`, `hash.ts` | 6; 18, 32 | `canonicalJson`, `hashFile`, `sha256Hex` | Reused |
| `apps/krate-demo/src/cli/stubs.ts` | 4-6 | `STUB_PHASES` with `validate: 7`, `run: 10` | Changed: `validate` and `run` leave the stub table |
| `apps/krate-demo/src/cli/run.ts`, `usage.ts`, `help.ts` | run.ts 12, 45-60; usage.ts 26; help.ts 13-14 | Dispatch, `CommandName`, help lines | Changed: the two commands (FR-060, FR-061) |
| `apps/krate-demo/package.json` | 13, 18 | `test:contracts` (five globs); `ajv` 8.20.0 | Changed: two new globs; no new dependency |
| `apps/krate-demo/tests/unit/contract-globs.test.ts` | 1-20 | Asserts the contract globs name existing files | Covers the new globs |
| `.github/workflows/demo-ci.yml` | 105-113 | The contract step (five globs) | Changed: two globs |
| `tools/hooks/guard-ci-gates.js` | 124-127 | The gate mirror of that step | Changed: two globs |
| `tools/lint-demo-plugin-names.js` | 9-12 | Scans `src/`, `authoring/`, `patterns/`, `host/src/`, `*.schema.json`; skips `tests`, `fixtures`, `examples` | Read; `FORMAT.md` and the schemas stay plugin-neutral |
| `specs/krate-demo-phase6/evidence/records/lane-p6/plugin-metadata.json` | whole | The committed Profundum snapshot: version 1.1.3.1, 91 parameters (only `morph.edit_target` not automatable, none read-only), 5 pages, 15 features, 73 presets, 3 patterns | Copied as the Profundum fixture's snapshot |

---

## Functional requirements

### A. The demo file contract

- **FR-001.** `contracts/demo-file/demo-file.schema.json` defines version 1 (DS1). The top level has:
  - required `schemaVersion`, `pluginId`, `pluginVersion`, `title`, `targetDurationMs`, `segments`, `narration`;
  - optional `demoType`, `shots`, `provenance`.

  Source: roadmap :1073-1075; DS12.
- **FR-002.** A segment has required `id`, `title`, `purpose`, `documentationReferences`, `startTimeMs`, `actions`,
  `narrationSegmentId`, and optional `featureIds` and `entry` (DS5). `entry` is optional and, where present, is
  `{ presetId?, parameters? }` applied off camera after the reset to defaults (Q6). Source: roadmap :1076-1077; D5.
- **FR-003.** The action variants are exactly the eight types of DS2 with the members listed there. The schema
  dispatches on `type`, and on `action` for `midi` (DS1). Source: roadmap :1078-1085.
- **FR-004.** `midi` events follow the plan's `MidiEvent` (`timeMs`, `type`, `channel?`, `note?`, `velocity?`,
  `controller?`, `value?`, plan :469-477), with Phase 5 DS10's ranges:
  - `note` 0..127;
  - `velocity` 1..127 on `noteOn` and 0..127 on `noteOff`;
  - `channel` 0..15, default 0.

  `controlChange` and `pitchBend` are structurally valid and refused semantically (FR-028). Source: roadmap
  :1078-1083; Phase 5 FR-105.
- **FR-005.** A narration entry has the members of DS12: `estimatedDurationMs` is required and `text` is non-empty
  (`minLength` 1 in the schema; an empty or absent `text` is `schema_violation`); each segment has exactly one
  narration entry (Q7). `pronunciationHints` and `deliveryNotes` are carried and never
  interpreted (S2). Source: roadmap :1086-1093.
- **FR-006.** Optional members:
  - `shots[]` is `{ segmentId, description }`. It is carried, shown under its segment in the report's `outline` and
    in the text rendering (DS16), and never executed. A shot whose `segmentId` names no segment is
    `unknown_demo_segment` (FR-030).
  - `demoType` is an enum whose only version 1 value is `short_feature_walkthrough` (Q8).
  - `provenance` is `{ manualUrl?, manualSha256?, model?, request? }`, within Phase 4 FR-040's bounds (32 members,
    depth 4, 16 KiB) and never interpreted.

  Source: roadmap :1094-1097; Phase 4 FR-040.
- **FR-007.** Every object is closed (`additionalProperties: false`). Identifiers follow DS12. Every count and length
  bound of DS15 is in the schema. Source: DS1, DS15.
- **FR-008.** Contract fixtures (`contracts/demo-file/fixtures/`, `demo-file-contract.test.mjs`, `node --test`):
  - one valid file per action variant;
  - one invalid file per required member, per closed object and per bound.

  The test asserts each verdict and, for the invalid files, the Ajv keyword. Source: the repo's contract-test form
  (`package.json:13`).

### B. `FORMAT.md`

- **FR-010.** `apps/krate-demo/authoring/FORMAT.md` holds the sections of DS18, is written for an LLM author, and is
  complete on its own: no reference to source code, no plugin name, and no reference to the internal planning
  document (the rule table carries no plan-check column, DS18). Source: roadmap :1098-1103.
- **FR-011.** The field reference lists every schema property path once, with its type, whether it is required, its
  allowed values or range, and where valid names come from (`catalog.json` kind, or "the demo ID grammar"). Source:
  roadmap :1098-1100.
- **FR-012.** The timeline chapter states D5 as confirmed in DS4, and answers each of plan §10.1's seven points in its
  own subsection, titled by the point:
  - timestamps relative to segment start;
  - sequential order with non-blocking effects;
  - ramp overlap;
  - MIDI scheduling;
  - waits and settling: the settle rule as DS8 states it, and the requested-duration statement of DS4 (durations
    in the file are requested automation and note durations on the host's sample clock; plugin smoothing, release
    tail and display lag are not part of them; follow a change with a `wait` to have it heard or seen settled);
  - failed actions (DS9, naming the run-time rule ID `action_failed`);
  - capture markers and narration (DS10, DS12).

  The chapter also gives the four timing classes as DS8's table, the "same time" rule of DS4 (file order within
  parameter actions and within MIDI actions; a parameter change and a note on one sample are simultaneous), the
  "sounding" definition of DS4, where a parameter rests after each transition and what clears known start values
  (DS6, with the run-time start of a ramp after a clearing action), and the entry state (DS5). Source: roadmap :1104-1113; plan §10.1; plan §7.4 (:437,
  :442).
- **FR-013.** The rule table lists every rule of the registry (FR-033) with its ID, severity, what triggers it and how
  to fix it, and no plan §11 or §9.5 column (DS18). The limits table equals `limits.ts`. Source: roadmap :1100-1101;
  DS15.
- **FR-014.** The report section shows a report's JSON and its text rendering for one report illustration (DS18), and
  says how to act on each field. Source: roadmap :1101.
- **FR-015.** The sync test `tests/unit/format-doc.test.ts` parses `FORMAT.md` and fails on any of these:
  - a schema property path not in the field reference;
  - a documented path not in the schema;
  - a rule in the registry not in the rule table, or the reverse;
  - a limit differing from `limits.ts`;
  - one of FR-012's seven subsection titles missing from the timeline chapter, or the "waits and settling"
    subsection without the requested-duration statement;
  - an `example` block with any error;
  - an `illustration: <ruleId>` block that does not produce exactly that rule among its errors, or whose rule is
    not in the list of rules that need no `context.json` (FR-070).

  Source: roadmap :1102-1103, :1152.

### C. The validator

- **FR-020.** `validateDemo(bytes: Uint8Array, context: ValidationContext): ValidationResult`. The context holds:
  - `snapshot` (a `readSnapshot` result) and its SHA-256;
  - `pluginBuild` {`pluginVersion`, `bundleSha256`};
  - `hostProfile` (DS13, the default);
  - `runConfiguration` (default 48000 Hz, block 256, stereo);
  - optional `presentationSchema`;
  - optional `pluginFacts` { `buses` (the shape of `PluginInfo['buses']`, `src/host/types.ts:159-163`: `audioInputs`,
    `audioOutputs`, `eventInputs`), `tailSamples?` (the decimal string of `WirePluginLoadResult`,
    `src/host/protocol.ts:101`) }.

  The validator is pure: no file, network or host access. Source: roadmap :1114; plan §11.
- **FR-021.** Order of checks:
  1. Size (`file_too_large`, DS15).
  2. UTF-8 and JSON parse (`not_json`).
  3. `schemaVersion` alone (`schema_version_unsupported`, naming the found and the supported version). Nothing else
     runs on another version.
  4. The schema (`schema_violation`, `noncanonical_name`).
  5. The semantic rules, on every structurally valid element.

  Source: DS1, DS16.
- **FR-022.** Plugin identity and version follow DS14. Source: plan §11 check 2.
- **FR-023.** Parameters: `unknown_parameter`, `parameter_read_only`, `ramp_not_automatable` (Q15),
  `ramp_on_stepped_parameter`, `value_out_of_range`, `not_a_step_value` (the normalized number only, within 1e-6 of a
  step; the finding lists the steps by name and value; a step's name as `value` is `schema_violation`, Q8). These apply to `set_parameter`,
  `sweep_parameter` and entry parameters. Source: plan §11 checks 3 to 6; DS7.
- **FR-024.** Presets, pages and patterns: `unknown_preset` (entry and action), `unknown_page`, `unknown_pattern`. A
  pattern's events are checked like `play_events`. Source: plan §11 checks 7, 8, 10.
- **FR-025.** MIDI:
  - `midi_value_out_of_range`;
  - `midi_events_out_of_order` (`timeMs` not non-decreasing within one `play_events`);
  - `missing_note_off`: a `noteOn` with no later `noteOff` of the same channel and note in the same action;
  - `unmatched_note_off`;
  - `note_retriggered`: a `noteOn` for a channel and note that is between its note-on and its note-off (a new note
    during an earlier note's release is allowed);
  - `note_past_segment_end`: a note-off after the segment's end (a release past the end is `segment_not_ended`,
    FR-026).

  Source: plan §11 checks 10 and 11; plan §9.5 "MIDI note-offs sent; no sustained notes left active".
- **FR-026.** The timeline (DS4, DS6, DS8, DS10, DS11):
  - `segments_out_of_order`, `segments_overlap`;
  - `contradictory_parameter`: overlapping transitions, or a set during a ramp of the same parameter;
  - `transition_past_segment_end`;
  - `transition_crosses_state_change`: a ramp or sweep still running at a `load_preset` or at an instant set of a
    non-automatable parameter (DS6);
  - `settle_too_short`: the settle rule of DS8, as a cursor difference;
  - `duplicate_marker`;
  - `segment_not_ended`: an effect outlasts the segment's final cursor, including a note's release (DS4 "Sounding"):
    every release must end at or before the final cursor, and a release that reaches into the gap before the next
    segment is still an error (Q4).
  - A ramp after a clearing action is not a finding: the compiler marks it run-time (DS6, FR-051, Q2).

  Source: plan §11 check 12; plan §9.5 "no contradictory parameter instructions"; plan §7.4 (:437).
- **FR-027.** Durations: `duration_out_of_limits` for every DS15 duration, and the warning `run_differs_from_target`.
  Source: plan §11 check 13; plan §9.5 "sensible action durations and waits".
- **FR-028.** Host support:
  - `action_not_supported` (for example, `select_page` under protocol v1);
  - `midi_type_not_supported` (`controlChange`, `pitchBend`, with the host's capability reason);
  - `presentation_unavailable`, `unknown_element`, `unsupported_action`, `invalid_action_arguments` (DS13).

  Source: plan §11 check 9; add. :1775; roadmap :1121-1123.
- **FR-029.** Audio and capture conditions (plan §11 check 14, plan :684):
  - `run_configuration_unsupported`: the run's sample rate is not a member of the host profile's six rates, or its
    block size is outside 32 to 4096 (DS13);
  - `plugin_has_no_event_input`: the file has a note and `pluginFacts.buses.eventInputs` is 0;
  - `plugin_has_no_audio_output`: `pluginFacts.buses.audioOutputs` is empty, so the audio capture condition cannot be
    met;
  - without `pluginFacts`, both plugin rules are listed in the report's `conditionsNotChecked`, never silently
    passed; without a finite `pluginFacts.tailSamples`, `release_tail` is listed there too (DS4 "Sounding").

  **What check 14 covers here, and what it does not.** Statically, the validator checks the conditions a file and its
  run configuration decide. The capture conditions that only a recording shows (the recording started, the correct
  window is captured, audio is present, the recording completed, the output is readable, the duration is plausible)
  cannot be checked from the file. Phase 9's recorder verifications check them (roadmap :1251-1253). This reduced scope
  is stated in `FORMAT.md`'s rule section. Source: plan §11; roadmap :1118.
- **FR-030.** Narration and references (plan §11 checks 15 and 16, the S3 form):
  - errors: `unknown_narration_segment`, `unknown_demo_segment` (a narration entry's `demoSegmentId`, or a shot's
    `segmentId`, names no segment), `narration_link_mismatch`, `duplicate_id`,
    `unsafe_key`, `unknown_reference`, `unknown_feature`, `provenance_out_of_bounds` (reusing
    `checkProvenanceBounds`, `src/project/parts.ts:162-188`);
  - review items (never errors): `needs_review` for every flag with its reason, and `unreferenced_narration` for every
    narration entry without a reference.

  Source: roadmap :1118-1121; :2083.
- **FR-031.** `too_many_simultaneous_changes` (DS15) is a non-blocking **warning** (Q5), beside DS19's quality
  warnings: more than 4 distinct parameters changed (an instant set, or a ramp or sweep running) within any 500 ms
  window. A file with only this finding is valid and is issued a `ValidatedDemo`. Source: plan §9.5 (roadmap
  :1124-1127), with the severity ruled by Q5.
- **FR-032.** The quality warnings of DS19. Source: roadmap :1128-1130.
- **FR-033.** The rule registry `src/validator/rules.ts` is one table: `{ id, severity, planCheck (1..16 | null),
  constraint (1..8 | null), needsContext (boolean), fixHint }`.
  - Every finding the validator emits names a registry rule.
  - Each of the sixteen plan §11 checks and each of the eight plan §9.5 constraints names at least one rule.
  - `FORMAT.md` prints the rules (ID, severity, trigger, fix); the plan mapping below stays in `rules.ts` and this
    spec (DS18).
  - `needsContext` is true exactly for the rules whose rule fixture carries a `context.json` (FR-070).

  | Plan §11 check | Rules |
  |---|---|
  | 1 schema version and structure | `file_too_large`, `not_json`, `schema_version_unsupported`, `schema_violation`, `noncanonical_name` |
  | 2 plugin identity / version | `plugin_mismatch`, `plugin_version_incompatible` (+ warning `plugin_version_differs`) |
  | 3 parameter IDs exist | `unknown_parameter` |
  | 4 writable / automatable | `parameter_read_only`, `ramp_not_automatable` |
  | 5 values in range | `value_out_of_range` |
  | 6 enumerated values valid | `not_a_step_value`, `ramp_on_stepped_parameter` |
  | 7 preset IDs exist | `unknown_preset` |
  | 8 page IDs exist | `unknown_page` |
  | 9 action types supported | `action_not_supported`, `midi_type_not_supported`, `presentation_unavailable`, `unknown_element`, `unsupported_action`, `invalid_action_arguments` |
  | 10 MIDI events valid | `midi_value_out_of_range`, `midi_events_out_of_order`, `unmatched_note_off`, `note_retriggered`, `unknown_pattern` |
  | 11 notes released | `missing_note_off`, `note_past_segment_end` |
  | 12 timeline valid, not contradictory | `segments_out_of_order`, `segments_overlap`, `contradictory_parameter`, `transition_past_segment_end`, `transition_crosses_state_change`, `settle_too_short`, `duplicate_marker`, `segment_not_ended` |
  | 13 durations within limits | `duration_out_of_limits` (+ warning `run_differs_from_target`) |
  | 14 audio / capture conditions (static part; the recording's conditions are Phase 9's, FR-029) | `run_configuration_unsupported`, `plugin_has_no_event_input`, `plugin_has_no_audio_output` |
  | 15 narration references exist | `unknown_narration_segment`, `unknown_demo_segment`, `narration_link_mismatch`, `duplicate_id`, `unsafe_key` |
  | 16 claims supported or flagged (S3 form) | `unknown_reference`, review `needs_review`, review `unreferenced_narration` |

  | Plan §9.5 constraint | Rules |
  |---|---|
  | 1 only declared parameter IDs and action types | `unknown_parameter`, `action_not_supported` |
  | 2 no unsupported controls or features | `unknown_feature`, `unknown_element`, `parameter_read_only` |
  | 3 ranges and discrete values respected | `value_out_of_range`, `not_a_step_value` |
  | 4 no contradictory parameter instructions | `contradictory_parameter` |
  | 5 sensible action durations and waits | `duration_out_of_limits` |
  | 6 MIDI note-offs sent | `missing_note_off` |
  | 7 no sustained notes left active | `note_past_segment_end` |
  | 8 no excess of simultaneous changes | `too_many_simultaneous_changes` |

- **FR-034.** No rule identifies meaning by array position. Links are by ID (segment ↔ narration, markers, catalog
  entries). Order on the video timeline is `startTimeMs`, and FR-026 requires the array order to agree with it. Source:
  the task's discipline "nothing semantic is positional".

### D. The report

- **FR-040.** `DemoFileValidator` exposes:
  - `validate(bytes, context)` (FR-020);
  - `renderText(report)` (DS16);
  - `tables(snapshot)`: the action types the host profile supports, the limits, and the catalog lookups. This is the
    source Phase 8's `catalog.json` uses (roadmap :1169-1174).

  Source: roadmap :1131-1135.
- **FR-041.** `contracts/validation-report/validation-report.schema.json` (DS16), with `node --test` fixtures (a valid
  and an invalid report, each required member missing in turn). Every report the validator produces validates against
  it (a vitest case over the whole fixture set). Source: roadmap :1133-1135.
- **FR-042.** Every error and warning finding carries `ruleId`, `path`, `allowed` and a non-empty `fixHint`, and
  carries `value` whenever the member at `path` exists (it is absent only when the finding is a missing member, or a
  whole-file finding, DS16). `allowed` for an unknown ID is the catalog's IDs of that kind, cut per DS16. Source:
  roadmap :1131-1133, :1147-1148.
- **FR-043.** The report records the demo file's SHA-256 and byte count, the snapshot's SHA-256, and the plugin build
  (`pluginVersion`, `bundleSha256`). Source: roadmap :1133-1135.
- **FR-044.** `reviewItems` lists every `needsReview` flag (narration ID, reason, path) and every unreferenced narration
  entry. A file with only review items is valid. Source: roadmap :1119-1121, :1153.
- **FR-045.** The report is deterministic: canonical JSON, findings in DS16's one total order (phase, then JSON
  Pointer, then rule ID) with the 200 cap applied after the sort, no timestamp, no absolute path. Source: DS16.

- **FR-046.** The report's `outline` lists, per segment, every action in file order with its JSON Pointer `path`,
  `type` (and `action` for `midi`), its resolved cursor time `atMs` and, for a transition, a note, a chord or a
  pattern, its end time `endMs`; `renderReportText` prints the same list under the segment (DS16, Q3). Actions carry
  no time in the file; the times are the cursor's (DS4). The validation-report schema (FR-041) requires these members.
  Source: Q3.

### E. The gate and the compiler

- **FR-050.** `ValidatedDemo` is issued only by `validate` for a result without errors. It is opaque and recorded in a
  module-private `WeakSet`, and it holds the demo SHA-256, the snapshot SHA-256, the `runConfiguration`, the
  `pluginFacts`, the parsed file and the parsed snapshot it was validated against (DS17, Q1). Source: roadmap :1136-1137, :1144-1145; S4.
- **FR-051.** `ExecutionEngine.compile(validated, options)` (DS17):
  - It refuses `not_validated`, `demo_file_changed` and `run_configuration_changed` (FR-055). It resolves every catalog ID from the snapshot copy inside
    `validated` and reads no snapshot from disk.
  - On success it returns a `CompiledDemo`: per segment, `entry` {`presetId?`, `parameters`}, `durationMs`,
    `durationSamples`, `transitions`, `midi`, `liveActions` and `markers`.
    - `transitions` (`TransitionForm`s) and `midi` (`MidiForm`s) are the two kinds of `ScheduleItem`
      (`src/host/types.ts:55`), each in file order, with absolute segment-relative `atMs` and, for each ramp, an explicit numeric `from` where the start is known
      or no `from` and `fromAtRunTime: true` where a clearing action cleared it (DS6, Q2). They are kept as two lists and never merged by file order: a transition and a note at one cursor time
      are simultaneous (DS4 "Same time").
    - `liveActions` are `load_preset`, `select_page` and `presentation` with their cursor ms, sample and timing class.
    - `markers` carry ms, sample and `holdable`.
  - It also returns the dry expansion of each segment's two lists to samples through `expandTransitions` and
    `expandMidi` (`src/host/transitions.ts:106`, `src/host/midi.ts:138`), with `resolve` from the snapshot copy's
    adapter view. The compiler adds no second expansion. The dry expansion's `current()` is the stand-in of DS6 (the
    snapshot default), so it throws nothing for a run-time ramp.

  Source: roadmap :1138; Phase 5 DS3.
- **FR-052.** A compiled segment leaves no note on: every `noteOn` has its `noteOff` at or before `durationSamples`.
  This is asserted at compile time as an internal invariant (a defect, never a user finding). Source: plan §9.5; Phase
  10's invariant (roadmap :1291).
- **FR-053.** `run_configuration` sample rates are the host profile's, and the compile rounds once per millisecond
  value with `msToSamples` (`Math.round` of a non-negative value, equal to `llround` there, DS4). Source: Phase 5 DS10.
- **FR-054.** `src/engine/failure.ts` exports the pure `failureOutcome(compiled, failedActionPaths)` of DS9: no I/O,
  no host, deterministic. It is the failed-action rule Phase 10 applies (roadmap :1293), and `timeline.test.ts` tests
  it in this phase (SC-005 row 6). Source: plan §10.1 ("how failed actions affect the rest of the run", :659); roadmap
  :1146.

- **FR-055.** The binding of the run's facts (DS17, Q1):
  - `ValidationContext` carries `runConfiguration` and optional `pluginFacts`, and the issued `ValidatedDemo` keeps
    both;
  - `compile` refuses with `run_configuration_changed` when `options.sampleRate` or `options.blockSize` differs from the
    bound `runConfiguration`;
  - validating again with a `pluginFacts.tailSamples` longer than a segment's last gap yields `segment_not_ended` and
    issues no `ValidatedDemo`, so the file `validate` accepted without facts is refused with them. (Without facts the
    release is `releaseAllowanceMs`, so such a file's last gap is already at least that long; plan §13 decision 2.)
  Source: Q1.

### F. CLI and project

- **FR-060.** `krate-demo validate <projectDir>` follows DS17. Its output is the text rendering, unchanged, in DS16's
  order: findings, then review items, then the outline (segment titles, purposes and durations, and every action with
  its resolved cursor time; FR-046; Phase 16, roadmap :1624; plan §13 decision 1). It writes only
  `validation/validation-report.json` and the manifest. Source: roadmap :1131-1135.
- **FR-061.** `krate-demo run <projectDir>` follows DS17 (the gate, then exit 3). It writes nothing, and
  `src/cli/run-gate.ts` imports, transitively, none of `src/host/launcher.ts`, `src/host/client.ts`,
  `src/host/adapter.ts`. `STUB_PHASES` loses `validate` and `run`; `help.ts` and `usage.ts` gain both. Source: roadmap
  :1136-1137.
- **FR-062.** `src/project/record.ts`:
  - recording a `validation-report` validates it against its schema and checks that its `demoFile.sha256` equals the
    `demo-file` input (`E_REPORT_INVALID` otherwise);
  - `checkGate` (:268-287) also refuses a report with `valid: false` (`E_NOT_GATED`, "validation-report has errors").

  Source: Phase 4 FR-100; S4.
- **FR-063.** `src/project/parts.ts:73` picks `['id', 'entry', 'actions']` for `segment-replay` (DS5). Phase 4's part
  tests gain a case: changing one segment's `entry` changes that segment's part only. Source: Phase 4 DS6.

### G. Fixtures, tests and CI

- **FR-070.** Rule fixtures live in `tests/fixtures/demo-files/rules/<ruleId>/accept.json` and `reject.json` (for
  review items: `flagged.json`), against the neutral example snapshot. A rule directory may hold a `context.json`
  that overrides members of the validation context, for all of its fixtures or, in per-fixture `accept` / `reject` /
  `flagged` sections, for one fixture each (a rule whose accept and reject differ only in context, such as
  `run_configuration_unsupported`, needs the sections; tasks correction 8):
  - `presentationSchema`: a fixture path to a `get_presentation_schema` response, which must itself validate against
    `contracts/presentation/get-presentation-schema.schema.json`;
  - `pluginFacts`, `runConfiguration`, `pluginBuild`.

  Rules that cannot fire under the default context need one: `unknown_element`, `unsupported_action`,
  `invalid_action_arguments` (a presentation schema), `plugin_has_no_event_input`, `plugin_has_no_audio_output`
  (`pluginFacts`), `run_configuration_unsupported` (a run configuration; its accept fixture uses 88200 Hz and its
  reject fixture 50000 Hz), `plugin_version_incompatible`, `plugin_version_differs` (a `pluginBuild`), and any other
  rule whose implementation shows the same need. `tests/unit/validator-rules.test.ts` iterates the registry, loads
  `context.json` where present, fails if any rule lacks either fixture, and fails if a rule's `needsContext` (FR-033)
  disagrees with the presence of its `context.json`. Source: roadmap :1141-1142.
- **FR-071.** The Profundum fixture `tests/fixtures/demo-files/profundum/demo.json` is hand-written against a copy of
  the lane-P6 snapshot (`tests/fixtures/demo-files/profundum/plugin-metadata.json`, with the source record's SHA-256
  noted in `README.md`). It has at least three segments, and between them it uses:
  - an entry preset;
  - an instant set of `morph.edit_target` (Q15);
  - a ramp and a sweep on continuous parameters, including one ramp of a parameter after the `morph.edit_target` set
    with no instant set of that parameter since, which compiles as a run-time ramp (DS6);
  - `play_note`, `play_chord`, `play_pattern` (`pattern.low_octave_walk`) and `play_events`;
  - a holdable marker (after the release, DS4 "Sounding");
  - a `needsReview` flag;
  - catalog and manual references.

  `tests/unit/validator-profundum.test.ts` holds a mutation table: one row per mutated copy of the file, with its
  expected rule ID and the plan §11 check it exercises. The rows cover exactly this list, and the test asserts the
  coverage of its rows' `planCheck` against it:
  - **Required:** checks 1 to 13, 15 and 16. Check 8 is a `select_page` with an unknown `pageId` (`unknown_page`,
    beside `action_not_supported`); check 9 has three rows: a `select_page` with a known page (`action_not_supported`),
    a `play_events` with a `controlChange` (`midi_type_not_supported`) and a `presentation` action
    (`presentation_unavailable`, Profundum has no presentation schema). Check 12 includes the DS6 row: an instant set
    of `morph.edit_target` while a ramp of another parameter runs, which yields `transition_crosses_state_change`.
  - **Excluded: check 14.** Its rules depend on the validation context (run configuration, `pluginFacts`), not on the
    file, so no mutated copy of the file can trigger them; their rule fixtures cover them (FR-070).

  Source: roadmap :1143.
- **FR-072.** `tests/unit/timeline.test.ts` has one case per plan §10.1 point (point 5 has three, point 7 two). Each
  case is built so that the other reading named in SC-005 gives a different result. It also has a case that follows a
  sweep with a ramp of the same parameter and checks the ramp's `from` for an odd and an even `halfCycles` (DS6).
  Source: roadmap :1146.
- **FR-073.** Withdrawn by review: a real-host validation case (a Profundum build, a live snapshot generation and a
  CI step) is not in this phase, whose roadmap entry "Does NOT: execute anything" (roadmap :1155). The roadmap's
  outcome "A hand-written Profundum demo file validates" (roadmap :1143) is met against the committed lane-P6
  snapshot copy in the gate (FR-071, SC-003).
- **FR-074.** CI and the gate mirror:
  - `package.json` `test:contracts`, `demo-ci.yml`'s contract step (:105-113) and `guard-ci-gates.js` (:124-127)
    gain `contracts/demo-file/*.test.mjs` and `contracts/validation-report/*.test.mjs`;
  - `check:no-ai` and `check:plugin-names` stay green.

  No new dependency.

---

## Success criteria

All on Windows.
- **Gate** is the vitest suite (`npm test`) plus `npm run test:contracts`, `typecheck` and `lint`.
- **Lane** is a lane below.
- **CI** is the roadmap-wide pull request.

- **SC-001.** 100 % of the registry's rules have an accept fixture that yields no error from that rule and a reject
  fixture that yields that rule at the fixture's declared JSON path, each under the default context plus the rule's
  `context.json` when it has one (FR-070). For review rules, a flagged fixture lists the item. Every `context.json`
  presentation schema validates against `get-presentation-schema.schema.json`, and `needsContext` agrees with the
  presence of `context.json` for every rule. Measured by `validator-rules.test.ts` (gate).
- **SC-002.** Each of the sixteen plan §11 checks and each of the eight plan §9.5 constraints maps to at least one
  rule, and each mapped rule passes SC-001. Measured by a table case over `rules.ts` (gate).
- **SC-003.** The Profundum fixture gives 0 errors against the lane-P6 snapshot copy, with no `pluginFacts`, and its
  `conditionsNotChecked` is exactly {`plugin_has_no_event_input`, `plugin_has_no_audio_output`, `release_tail`}.
  Every mutation row yields its expected rule ID, no mutation yields 0 errors, and the rows' `planCheck` values cover
  exactly FR-071's required list (checks 1 to 13, 15, 16). Measured by `validator-profundum.test.ts` (gate).
- **SC-004.** The gate holds in each of these cases, all asserted by `gate.test.ts` (gate):
  - (a) `compile` on an issued `ValidatedDemo`, with `demo.json` unchanged, succeeds;
  - (b) after one byte of `demo.json` is flipped, `compile` with the earlier `ValidatedDemo` refuses
    `demo_file_changed`;
  - (c) after `demo.json` is replaced by a different file that is itself valid, `compile` with the earlier
    `ValidatedDemo` refuses `demo_file_changed`;
  - (d) after `demo.json` is rewritten with the same bytes, `compile` succeeds;
  - (e) a hand-built object with the same fields is refused `not_validated`;
  - (g) `compile` with `sampleRate` 44100 on a `ValidatedDemo` validated at 48000, and with `blockSize` 512 on one
    validated at 256, refuses `run_configuration_changed`; with the validated values it succeeds;
  - (h) a file valid without `pluginFacts` whose segment ends 2500 ms after its last note-off (past the 2000 ms
    `releaseAllowanceMs`), validated again with a `pluginFacts.tailSamples` of 3 s at the run rate (144000 samples at
    48 kHz), yields `segment_not_ended` and no `ValidatedDemo` (plan §13 decision 2);
  - (f) after the project's snapshot file on disk is changed (one parameter removed), `compile` with the earlier
    `ValidatedDemo` returns the same `CompiledDemo` as in (a): it resolves from the snapshot copy it carries and
    reads no snapshot from disk.
- **SC-005.** Each of the seven plan §10.1 points has a case that passes under this spec's reading and fails under the
  named other reading (gate, `timeline.test.ts`):

  | Point | This reading | The other reading the case would fail under |
  |---|---|---|
  | (1) timestamps | segment-relative | video-relative: a segment at `startTimeMs` 30000 compiles its first note to sample 0, not 1440000 |
  | (2) order | only `wait` advances | every action advances by its duration: a 2000 ms ramp followed by a note puts the note at ms 0 |
  | (3) ramp overlap | same-parameter overlap refused, different parameters allowed | last-wins: the overlapping pair yields `contradictory_parameter` |
  | (4) MIDI | event times relative to the action | relative to the segment: a `play_events` after a 1000 ms wait puts `timeMs` 0 at 1000 ms |
  | (5a) settle | a must-complete action needs `settleMs` before the next fixed-time or must-complete action | none: `load_preset` followed by a note 100 ms later yields `settle_too_short` |
  | (5b) settle boundary | the rule is a cursor difference (DS8) | "the next action" includes `wait`: `load_preset, wait 300, play_note` is accepted (no `settle_too_short`), and `load_preset, wait 299, play_note` yields `settle_too_short` |
  | (5c) settle exemption | concurrent-class actions are exempt | every action counts: `load_preset` followed directly by `highlight` (under a fixture presentation schema) yields no `settle_too_short` |
  | (6) failed actions | the segment stops, later segments run | the run stops: `failureOutcome` (FR-054) on a compiled two-segment file with a failure at `/segments/0/actions/3` gives segment 0 attempted through action 3 with actions 4 onward not run, segment 1 running in full, cleanup {`releaseNotes`, `resetPresentationState`}, segment 0 `recordingUsable: false`, segment 1 `recordingUsable: true`, and status `failed` with one `action_failed` finding at `/segments/0/actions/3`; the other reading would mark segment 1 not run |
  | (7a) markers | holdability computed | author-declared: a marker during a sounding note reports `holdable: false` |
  | (7b) markers and release | sounding includes the release (DS4) | note-off ends the sound: with `releaseAllowanceMs` 2000 and no `pluginFacts`, a marker 10 ms after a note-off reports `holdable: false`, and a marker 2001 ms after it reports `holdable: true` |

- **SC-006.** 100 % of error and warning findings across all fixtures carry `ruleId`; a JSON Pointer that resolves in
  the file (or names the missing member's parent), except the root pointer `""` of the whole-file rules
  `file_too_large` and `not_json`, which are the whole exemption list and which the test asserts; `value` whenever the
  member at `path` exists (absent only when the finding is a missing member or a whole-file finding); `allowed`; and a
  non-empty `fixHint`. `report-text.test.ts` and `validator-rules.test.ts` assert this over every fixture finding. The
  text rendering of each rule fixture's and the Profundum fixture's report equals its pinned `.txt`. A file with more
  than 200 findings, mixing schema and semantic findings, keeps exactly the first 200 in DS16's total order, and its
  pinned `.txt` names which (gate, `report-text.test.ts`).
- **SC-007.** `schemaVersion` 2 and `"1"` each yield `schema_version_unsupported`, and the message names the found
  and the supported version. An absent `schemaVersion` yields `schema_violation` naming the missing member. A file with
  `pluginVersion` `2.0.0.0` against build `1.1.3.1` yields `plugin_version_incompatible`, naming both. Gate.
- **SC-008.** Every printed shape is either **accepted** (its findings include no `schema_violation` and no
  `noncanonical_name`) or refused by `noncanonical_name` or `schema_violation` with a fix hint naming the canonical
  form. Each row places the one action, written exactly as printed (values filled in), in an otherwise-valid
  one-segment file against the neutral example snapshot (which declares `filter.cutoff`), followed by a `wait` long
  enough for every effect and with a `targetDurationMs` equal to its run, and lists the row's full expected rule set,
  errors and warnings (gate, a table case):

  | Source | Shape | Context | Verdict | Full expected rule set |
  |---|---|---|---|---|
  | plan :614-619 | `set_parameter` with `rampDurationMs` | default | accepted | warning `change_not_heard` (no note in the file, DS19) |
  | plan :620-623 | `wait` | default | accepted | none |
  | plan :624-627 | `midi` with `events`, no `action` | default | refused | `noncanonical_name` (fix hint `"action": "play_events"`) |
  | plan :628-631 | `load_preset` | default | accepted | none |
  | plan :632-635 | `select_page` | default | accepted | `action_not_supported` (DS13) |
  | plan :636-640 | `presentation` with `action` and `args`, no `elementId` | default | refused | `noncanonical_name` (fix hint `"arguments"`), `schema_violation` (fix hint names `elementId`) |
  | plan :641-644 | `capture_marker` | default | accepted | none |
  | add. :1741-1745 | `presentation` `select` `main.filter_tab` | fixture presentation schema | accepted | none |
  | add. :1746-1753 | `presentation` `highlight` `filter.cutoff_control`, `style` `demo_focus` | fixture presentation schema | accepted | none |
  | add. :1754-1758 | `"type": "parameter"` | default | refused | `noncanonical_name` (fix hint `"type": "set_parameter"`) |
  | add. :1759-1765 | `midi` `play_note` 36, 100, 3000 ms | default | accepted | none |
  | add. :1766-1770 | `presentation` `clear_highlight` `filter.cutoff_control` | fixture presentation schema | accepted | none |
  | add. :1741-1753, :1766-1770 | the three presentation actions above | default (no presentation schema) | accepted | `presentation_unavailable` (DS13) |

  The fixture presentation schema (API major 1) declares `main.filter_tab` of type `tab` advertising `select`, and
  `filter.cutoff_control` of type `control` advertising `highlight` and `clear_highlight`
  (`presentation-api.md:198-207`), with `demo_focus` among its `highlightStyles`; it validates against
  `get-presentation-schema.schema.json`.
- **SC-009.** `format-doc.test.ts` (FR-015) passes, with 0 undocumented and 0 phantom properties, 0 missing rules, 0
  differing limits and all seven timeline subsections present. Every `example` block validates with 0 errors
  (roadmap :1152, literally), and every `illustration` block yields exactly its named rule and names only a rule that
  needs no `context.json` (gate).
- **SC-010.** A file with three `needsReview` flags is valid, and its report and text rendering list all three with
  their reasons. A file with two `shots[]` entries for one segment yields a report whose `outline` and text rendering
  list both descriptions under that segment, in file order (gate).
- **SC-011.** Every report produced in the gate validates against the validation-report schema, and the contract
  fixtures pass under `node --test` (gate, `npm run test:contracts`).
- **SC-012.** The Profundum fixture compiled at 48000 Hz and block 256 meets all of these (gate, `compile.test.ts`):
  - every action and marker position, every ramp's and sweep's start and end, and every note event's sample equals
    `Math.round(ms · 48)` of its millisecond time (`msToSamples`, DS4);
  - every ramp's interior points lie at `start + k · 64` (`rampPointStep(256)` = 64, PD7,
    `src/host/transitions.ts:26-29`), with the end point exactly at `start + Math.round(durationMs · 48)`; a sweep's
    half-cycle joints lie at `start + Math.round(k · L / halfCycles)` (`src/host/transitions.ts:156`), with interior
    points every 64 samples from each joint;
  - every ramp has a numeric `from` or is marked run-time (`fromAtRunTime: true`, no `from`), and the fixture has at
    least one of the latter (DS6, Q2);
  - the dry expansion through `expandTransitions` and `expandMidi` throws nothing;
  - every `noteOn` has its `noteOff` at or before the segment's `durationSamples`, and every note-off plus the
    release (DS4 "Sounding", here `releaseAllowanceMs`) is at or before the segment's end.
- **SC-013.** `validate` on a temporary project (gate, `validate-cli.test.ts`):
  - exits 0 for a valid file and 1 for an invalid one;
  - records `demo-file` and `validation-report`;
  - prints the outline, every review item and every finding;
  - two runs give byte-identical reports;
  - `git status` of the repo is unchanged;
  - without a current snapshot, it exits 1 naming `krate-demo metadata`.
- **SC-014.** `run` on an invalid file exits 1 with the report's text rendering on stdout; on a valid file it exits 3
  with exactly the line `krate-demo run: replay not implemented yet (roadmap Phase 10)`. In both cases the project
  directory's recursive listing, with every file's bytes, is identical before and after (`run` writes nothing). A
  source-scan case asserts that the transitive import graph of `src/cli/run-gate.ts` contains none of
  `src/host/launcher.ts`, `src/host/client.ts`, `src/host/adapter.ts` (gate).
- **SC-015.** Recording a replay kind (for example `execution-log`) under a current report with `valid: false` is
  refused `E_NOT_GATED`. A report whose `demoFile.sha256` differs from the recorded demo file is refused
  `E_REPORT_INVALID` (gate, `record.test.ts`).
- **SC-016.** Changing segment B's `entry` makes only `segment-replay:B` stale (`staleness.test.ts`, gate).
- **SC-017.** The host profile equals `host-capabilities.schema.json`'s MIDI consts, its sample-rate `const` array
  (element for element: 44100, 48000, 88200, 96000, 176400, 192000) and its block-size `min` / `max` consts (gate).
- **SC-018.** `npm run check:no-ai` and `npm run check:plugin-names` pass. `package.json` dependencies are unchanged
  apart from scripts (gate).
- **SC-019.** Withdrawn by review with FR-073 (no real-host case in a phase that executes nothing, roadmap :1155).
- **SC-020.** CI: the contract step runs the two new globs with 0 failures, and the gate mirror lint passes (CI,
  PENDING-CI until the roadmap PR).
- **SC-021.** `timeline.test.ts` and `compile.test.ts` (gate): a sweep of a parameter followed by a ramp of the same
  parameter compiles the ramp's `from` equal to the sweep's `to` for `halfCycles` 3 and to its `from` for
  `halfCycles` 2 (`src/host/transitions.ts:162`). A file that sets a non-automatable parameter instantly and then
  ramps another parameter not re-set since validates with no finding and compiles that ramp with no `from` and
  `fromAtRunTime: true`; the same file with an instant set of the ramped parameter between them compiles the ramp with
  a numeric `from`; a ramp after a `load_preset` is run-time likewise; a ramp still running at that non-automatable
  set yields `transition_crosses_state_change`; the dry expansion of a run-time ramp throws nothing, and the rule
  `ramp_start_unknown` is absent from the registry.
- **SC-022.** A `play_note` and a `set_parameter` at the same cursor time compile into the two separate lists
  (`transitions`, `midi`) on the same sample, and swapping their file order changes neither list (DS4 "Same time"). Two
  instant sets of different parameters at one cursor time keep file order in the `transitions` expansion (gate,
  `compile.test.ts`).

- **SC-023.** A segment with `set_parameter`, `wait 500`, `play_note` (`durationMs` 1000) and a ramp
  (`rampDurationMs` 2000) yields an `outline` whose `actions` list has each action in file order with `atMs` 0, 500
  and 500 (the ramp, after the note, at the same cursor time) and `endMs` 1500 for the note and 2500 for the ramp, and
  the text rendering prints the same times (the report schema requires them; gate, `report-text.test.ts`).
- **SC-024.** `segment_not_ended` (Q4), gate, `validator-rules.test.ts`: with `releaseAllowanceMs` 2000 and no
  `pluginFacts`, a note-off 1999 ms before the segment's final cursor yields `segment_not_ended`, one exactly 2000 ms
  before it is accepted; with `pluginFacts.tailSamples` for 1000 ms the thresholds are 999 and 1000 ms; a segment
  followed by a 5000 ms gap before the next `startTimeMs` still yields the error.
- **SC-025.** `too_many_simultaneous_changes` (Q5), gate, `validator-rules.test.ts`: five distinct parameters changed
  within one 500 ms window yield the warning with severity `warning`, `valid: true` and an issued `ValidatedDemo`;
  four yield no finding; the same parameter changed five times yields none. The registry gives the rule severity
  `warning` (FR-033).
- **SC-026.** `entry` (Q6), gate, `compile.test.ts` and the contract fixtures: a file without `entry` on any segment
  validates and compiles with an empty entry (`parameters: []`, no `presetId`); a segment with
  `entry` {`presetId`, `parameters`} compiles with both, applied before the segment's first action and not counted
  toward its duration; the schema accepts `entry` absent and present and does not require it.
- **SC-027.** Narration (Q7), gate, contract fixtures and `validator-rules.test.ts`: a narration entry with `text` `""`
  yields `schema_violation` at `/narration/<i>/text`; one without `estimatedDurationMs` yields `schema_violation`; a
  segment with no narration entry yields `unknown_narration_segment`, and one with two entries naming it yields
  `narration_link_mismatch` or `duplicate_id`; the schema states `minLength` 1 for `text`.
- **SC-028.** Stepped values (Q8), gate, `validator-rules.test.ts`: for a stepped parameter, a number within 1e-6 of
  a step is accepted; a number 1e-3 from every step yields `not_a_step_value` whose finding lists every step by name
  (over 32 steps: the 8 nearest by value plus a count, plan §13 decision 3)
  and value; the step's name as a string `value` yields `schema_violation`.

---

## Lanes that need the user or the main loop

No agent runs these. Each is a script under `specs/krate-demo-phase7/evidence/` with an entry in `lanes.md`; its
compliance row stays `pending-lane` until its record exists.

- **Lane CI (the user).** SC-020. The user opens the roadmap-wide pull request into `main`. Record: the job log lines
  quoted in `compliance.md`.

Not needed by this phase:
- a plugin build or a real-host session: the phase executes nothing (roadmap :1155), and its Profundum outcome is met
  against the committed lane-P6 snapshot copy (FR-071);
- pluginval, `tools/gen-screenshots.js` and the CPU lane: no product plugin code, no editor, no audio path;
- a window or a recording, and voice files;
- an authoring trial with an LLM: Phase 8 tests whether `FORMAT.md` is good enough.

---

## Contracts

| Contract | Version | Written by | Read by | Version check |
|---|---|---|---|---|
| Demo file `demo.json`, schema `contracts/demo-file/demo-file.schema.json`, `$id` `urn:krate-demo:demo-file:v1` (new) | `schemaVersion` 1 | The author (an LLM or a person) | The validator (FR-020); the project part extractor (FR-063); Phase 8 (exports the schema), Phases 10, 12, 14 | First, before the schema runs (FR-021): another version is `schema_version_unsupported`, naming both. **Any schema change lands in the same commit as the matching `FORMAT.md` change; FR-015 fails otherwise** |
| `apps/krate-demo/authoring/FORMAT.md` (new) | Names demo-file `schemaVersion` 1 in its first line | A person | The LLM author (through Phase 8's pack) | FR-015's sync test, against the schema, the registry and the limits |
| Validation report `validation/validation-report.json`, schema `contracts/validation-report/validation-report.schema.json`, `$id` `urn:krate-demo:validation-report:v1` (new) | `schemaVersion` 1 | `validate` (FR-060) | `ProjectManager` on record (FR-062), `checkGate`; Phase 10, Phase 16 | On record: the schema, including `schemaVersion` const 1 (FR-062) |
| Rule registry and limits (`src/validator/rules.ts`, `limits.ts`) | Ride the demo-file version | This phase | `FORMAT.md` (FR-015), `tables()` for Phase 8's `catalog.json` | Through the sync test |
| `CompiledDemo` (TypeScript, in memory) | n/a | `ExecutionEngine.compile` | Phase 10 | Typed; `ScheduleItem` unchanged (`src/host/types.ts:55`) |
| Metadata snapshot, `urn:krate-demo:plugin-metadata:v1` | 1, unchanged | Phase 6 | The validator's lookups | `readSnapshot` (`src/metadata/snapshot.ts:60-75`) |
| MIDI pattern, `urn:krate-demo:midi-pattern:v1` | 1, unchanged | A person | Through the snapshot's authoring view | Unchanged |
| Presentation `get_presentation_schema` response, `urn:krate-demo:presentation:v1` | API major 1, unchanged | The plugin (Phase 12) | The validator, when supplied | `apiVersion.major` 1, else `presentation_unavailable` naming the found version |
| Host protocol v1, `host-capabilities.schema.json` | 1, unchanged | The host | Mirrored by the host profile | SC-017 equality test |
| Project manifest `urn:krate-demo:project:v1` | 1, unchanged | `ProjectManager` | `ProjectManager` | Unchanged. The segment-replay fingerprint definition changes (FR-063). No project has recorded a replay kind yet (`validate` and `run` were stubs), so no manifest in use is affected |

---

## Safety

- **Where plugins come from.** Nowhere: no gate case and no lane of this phase loads a plugin or starts a host. The
  Profundum fixture reads the committed lane-P6 snapshot copy.
- **Settings locations.** The validator and compiler touch none. No editor opens, so no remembered zoom is touched.
- **Where files are written.** `validate` writes only `validation/validation-report.json` and the manifest of the
  project the user names; `run` writes nothing. Tests write projects under the OS temp directory and remove them. No
  test writes to the repo tree, a system plug-in folder, `%PROGRAMDATA%` or the user's settings.
- **What reaches the plugin.** Nothing in this phase. An unvalidated or changed file cannot reach `compile` (FR-050,
  FR-051). Phase 10 inherits that gate.
- **No AI and no network.** There is no model call, speech service or MCP server, and no new dependency. The manual is
  never read (S3).
- **What a test must never touch.** The system VST3 folders, the real settings, `%PROGRAMDATA%\Krate Audio`, an
  installed plugin, any audio device, the desktop, the network, CI.

---

## Edge cases (as far as this phase reaches them)

| Case | Behaviour |
|---|---|
| Invalid demo file: not JSON, not UTF-8, over 1 MiB | `not_json` or `file_too_large`, at path `""`. Nothing else runs; `valid: false` |
| Stale demo file (edited after validation) | `compile` refuses `demo_file_changed` (FR-051). `status` shows the report not current (Phase 4); FR-100 refuses replay records |
| Unknown parameter, preset, page, pattern, feature, element | `unknown_parameter`, `unknown_preset`, `unknown_page`, `unknown_pattern`, `unknown_feature`, `unknown_element`, each with the nearest catalog IDs in `allowed` |
| Ramp or sweep on a non-automatable parameter | `ramp_not_automatable` (Q15). An instant set of it is accepted |
| Ramp on a stepped parameter, or a value between steps | `ramp_on_stepped_parameter`, `not_a_step_value` |
| Ramp after a preset load, or after an instant set of a non-automatable parameter (Profundum's Edit Target), on a parameter not set since | Accepted; compiled with no `from` and `fromAtRunTime: true`, read from the host at run time (DS6, Q2) |
| `compile` with a sample rate or block size other than the validated one | `run_configuration_changed` (FR-055) |
| More than 4 distinct parameters changing within 500 ms | Warning `too_many_simultaneous_changes`; the file stays valid (Q5) |
| A ramp running across a preset load or a non-automatable set | `transition_crosses_state_change` (DS6) |
| A note left on, retriggered, or released after the segment end | `missing_note_off`, `note_retriggered`, `note_past_segment_end`. The compiler's invariant (FR-052) makes a compiled note without a note-off a defect |
| A note's release running past the segment's final cursor, even into the gap before the next segment | `segment_not_ended` (DS4 "Sounding": the plugin's tail when supplied, else `releaseAllowanceMs`) |
| Notes left on after an abort | Not reached (Phase 10 cleanup). This phase guarantees every compiled segment releases its notes, so cleanup only handles notes cut off by the abort |
| A plugin crashes or hangs | Not reached: nothing in this phase starts a host |
| Editor closed during a run; recorder not running | Not reached (Phases 9, 10, 12). The failed-action rule (DS9) is what those phases apply |
| Missing or mis-sized voice file | Not reached (Phase 14). Narration IDs are safe file keys (`unsafe_key`, DS12) |
| Catalog or contract version mismatch | Demo file: `schema_version_unsupported`. Snapshot: `readSnapshot` refuses another version (`schema_version`). Presentation schema of another major: `presentation_unavailable`. Plugin version: DS14 |
| `select_page` today | `action_not_supported` until Phase 12 provides page selection |
| Presentation action without a discovered schema | `presentation_unavailable` |
| `controlChange` / `pitchBend` | `midi_type_not_supported`, with the host's reason |
| The plugin's buses and tail are unknown (dry `validate`) | `plugin_has_no_event_input`, `plugin_has_no_audio_output` and `release_tail` are listed in `conditionsNotChecked` |
| A plugin with no audio output | `plugin_has_no_audio_output` (when `pluginFacts` is supplied) |
| A run configuration of 50000 Hz | `run_configuration_unsupported`: the rate is not in the host profile's list |
| A narration segment for no demo segment, or the reverse | `unknown_demo_segment`, `unknown_narration_segment`, `narration_link_mismatch` |
| Segment and narration IDs differing only in case | `duplicate_id` (NTFS keys, Phase 4 FR-019) |
| A non-canonical spelling | `noncanonical_name`, naming the canonical form; never normalised |
| More than 200 findings | The first 200 in DS16's total order (phase, JSON Pointer, rule ID), plus the count of the rest |

---

## New components

| Module / file | Purpose |
|---|---|
| `apps/krate-demo/contracts/demo-file/` (`demo-file.schema.json`, `fixtures/`, `demo-file-contract.test.mjs`) | FR-001 to FR-008 |
| `apps/krate-demo/contracts/validation-report/` (`validation-report.schema.json`, `fixtures/`, `validation-report-contract.test.mjs`) | FR-041 |
| `apps/krate-demo/authoring/FORMAT.md` | FR-010 to FR-014 |
| `apps/krate-demo/src/validator/` (`index.ts` filled; `schemas.ts`, `rules.ts`, `limits.ts`, `host-profile.ts`, `timeline.ts`, `semantic.ts`, `quality.ts`, `report.ts`, `render-text.ts`, `gate.ts`) | FR-020 to FR-045, FR-050 |
| `apps/krate-demo/src/engine/` (`index.ts` gains `compile`; `compile.ts`; `failure.ts`) | FR-051 to FR-054 |
| `apps/krate-demo/src/cli/` (`validate.ts`, `run-gate.ts`; `run.ts`, `stubs.ts`, `usage.ts`, `help.ts` changed) | FR-060, FR-061 |
| `apps/krate-demo/src/project/` (`record.ts`, `parts.ts` changed) | FR-062, FR-063 |
| `apps/krate-demo/tests/fixtures/demo-files/` (`example/` neutral snapshot, build and fixture presentation schema; `rules/<ruleId>/` with an optional `context.json`; `profundum/` file, snapshot copy, `README.md`, mutation table; pinned `.txt` reports) | FR-070, FR-071, SC-006, SC-008 |
| `apps/krate-demo/tests/unit/` (`validator-rules`, `validator-profundum`, `timeline`, `gate`, `compile`, `report-text`, `format-doc`, `validate-cli`, `host-profile` tests; changes to `interfaces`, `record`, `parts`, `staleness`) | FR-015, FR-070 to FR-072 |
| `package.json` (`test:contracts`), `.github/workflows/demo-ci.yml`, `tools/hooks/guard-ci-gates.js` | FR-074 |
| `specs/krate-demo-phase7/evidence/lanes.md` | Lane CI |

---

## Open questions

None. The decisions the roadmap hands to this spec (DS1 to DS19) were put to the user; their rulings are in
"Clarifications" below and in the DS and FR rows they changed.

---

## Review notes

- **Issues with two offered resolutions.** For the failed-action point (6), the pure `failureOutcome` function was
  chosen over deferring the point to Phase 10, so the roadmap outcome "each of the seven timeline points has a test
  that fails under the other reading" (roadmap :1146) is met in this phase. For invalid `FORMAT.md` snippets, the
  literal reading of roadmap :1152 was kept: they are "report illustrations", not examples. For the real-host case,
  FR-073, SC-019, Lane P7 and the CI step were dropped rather than raised as a DS, because roadmap :1155 says the
  phase executes nothing and SC-003 already meets roadmap :1143 against the committed snapshot copy.
- **Sounding.** Of the two offered definitions, both were combined: the plugin's tail when `pluginFacts` supplies a
  finite one, else the configured `releaseAllowanceMs`, with `release_tail` in `conditionsNotChecked`. The host's
  `plugin.load` reply already carries the tail (`src/host/protocol.ts:101`), so no new host fact is invented.
- **Renamed rule.** `transition_crosses_preset_load` became `transition_crosses_state_change`, because the DS6
  clearing rule extends it to instant sets of non-automatable parameters.
- **New rule IDs.** `file_too_large` (the size check gets its own whole-file rule so its path exemption is by rule
  ID), `plugin_has_no_audio_output`, and the run-time ID `action_failed` (outside the validator's registry).
- No issue was rejected.

---

## Clarifications

### Session 2026-12-18

- Q1: What binds the run-time facts (sample rate, block size, the loaded plugin's buses and tail) to the validation
  the gate issues? Decision: `ValidatedDemo` also binds `runConfiguration` and `pluginFacts`; `compile` refuses
  different options (`run_configuration_changed`); Phase 10 re-runs `validateDemo` with the loaded plugin's buses and
  tail before `compile`, so `run` can refuse a file `validate` accepted when the real tail outlasts a segment.
  [FR-050, FR-051, FR-055, SC-004]
- Q2: Where does a `set_parameter` ramp start when the file cannot know the parameter's value? Decision: the compiler
  leaves `from` unresolved for such a ramp (marked run-time) and Phase 10 reads it from the host at run time; there is
  no `ramp_start_unknown`; the dry expansion uses a stand-in `current()`; SC-012 becomes "every ramp has a `from` or
  is marked run-time". The clearing-rule sub-choice does not apply. [FR-026, FR-051, SC-012, SC-021]
- Q3: How does the file express when each action happens? Decision: the same implicit cursor (only `wait` advances it;
  actions carry no time), but the report's outline and text rendering list every action with its resolved cursor time
  (and a transition's or note's end). [FR-046, SC-023]
- Q4: Must a note's release end inside its own segment? Decision: yes; every release ends at or before the segment's
  final cursor (error `segment_not_ended`). [FR-026, SC-024]
- Q5: Is "too many simultaneous changes" a blocking error? Decision: no; more than 4 distinct parameters within any
  500 ms window is a non-blocking warning, beside DS19's quality warnings. [FR-031, FR-033, SC-025]
- Q6: How does a segment state its starting point? Decision: optional `entry` {`presetId?`, `parameters?`}, applied off
  camera after the reset to defaults. [FR-002, FR-063, SC-016, SC-026]
- Q7: What must each segment's narration entry contain? Decision: exactly one narration entry per segment,
  `estimatedDurationMs` required, `text` non-empty (`minLength` 1 stated in the schema). [FR-005, SC-027]
- Q8: How does a file write the value of a stepped parameter? Decision: the normalized number only, matching a step
  within 1e-6; the finding lists the steps by name and value. [FR-023, SC-028]
- Plan §13 decisions (2026-12-18, the user, after the plan stage):
  - Decision 1: the text rendering keeps DS16's order (findings, review items, outline), and `validate` prints it
    unchanged. [FR-060, SC-013]
  - Decision 2: SC-004 (h) uses a segment ending 2500 ms after its last note-off and a 3 s tail (144000 samples at
    48 kHz); `releaseAllowanceMs` stays 2000. [FR-055, SC-004]
  - Decision 3: a `not_a_step_value` step list over 32 entries is cut to the 8 nearest by value plus a count of the
    rest. [DS16, FR-023, SC-028]
  - Tasks correction 8: a rule fixture's `context.json` may hold per-fixture `accept` / `reject` / `flagged`
    sections. [FR-070]
