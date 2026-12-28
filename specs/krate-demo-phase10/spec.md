# Feature Specification: Krate Demo Phase 10: Execution Engine, Observability and Recovery

**Spec slug:** `krate-demo-phase10`
**Roadmap:** `specs/Krate-demo-roadmap.md` → Phase 10 (lines 1284-1328: the purpose :1288-1291, components
:1293-1313, measurable outcomes :1315-1326, "Does NOT" :1328). Decisions log S1 (the application replays a file it
did not write, :51-54), S4 (validation is the only gate, :60-61). Research row R28 (jobs, cancellation, progress, crash
recovery, :488). Dependency Graph: Phase 10 needs 5, 7 and 9 (:2003). Plan Coverage Matrix rows §4 (:2213), §18
(:2251), §11 (:2286). Removed by ruling and not built here: approval records and the approved execution plan
(:2097-2098), the documentation ingester, the planner, text-to-speech and the MCP server (S1 to S3, :51-59).
**Plan sections read in full** (`specs/ai_vst_demo_production_system_plan.md`): §4 (:62-157), §10 and §10.1
(:589-662), §11 (:666-690), §15 (:821-838), §16 (:842-889), §18 (:899-924), §19.2 (:940-946), §20 packaging
(:1021-1024), §21 Milestone 2 (:1044-1051), addendum §11 (:1790-1809).
**Depends on:**
- Phase 4: the project layout. One execution log, one screen recording and one plugin-audio file per demo segment
  (`specs/krate-demo-phase4/spec.md` DS5 :139-147, FR-097 :770-778). The replay gate FR-100 (:791-795). Jobs and
  locking handed to Phase 10 (:1111). `ProjectManager.forget` for the entries of a removed segment, which "Phases 10
  and 14 call" (FR-098 :779-785, its Q2 decision :1204-1206, the edge case :1103): carried by FR-070 and SC-024.
- Phase 5: the demo host and `HostAdapter` (`specs/krate-demo-phase5/spec.md` FR-054, FR-062, FR-064 to FR-066,
  FR-090, FR-091, FR-106, FR-111, FR-112 / DS11, FR-141 to FR-148).
- Phase 7: the gate, the compiler and the failed-action rule. `specs/krate-demo-phase7/spec.md` DS5 :225-238, DS6
  :239-271, DS8 / DS9 :285-318, DS17 :458-491. The hand-offs are R2, R10 and R11 in `specs/krate-demo-phase7/plan.md`
  :1289, :1297 and :1298. R11's "Phase 10's interface test asserts its operations' parameter types" is SC-023.
- Phase 9: the capture controller. `specs/krate-demo-phase9/spec.md` FR-066 :660-665 and the Clarification
  :78-80. The carrier is A-5 in `specs/krate-demo-phase9/plan.md` :1188.

**Status:** DRAFT. Specification only, no implementation. Krate Demo is a Windows application (user ruling
2026-12-15). The application contains no AI.
**Date:** 2026-12-19. Verified against `feat/krate-demo` at `aade76f88` (working tree clean).

---

## Overview

Phase 10 builds the **execution engine**: the replay that ruling S1 asks for (roadmap :1288-1291). It is the plan's
component "Execute validated actions deterministically" (plan §4).

**What a run does**
- The engine takes a demo file only as a `ValidatedDemo`: the validation result Phase 7's gate issues, bound to the
  SHA-256 of the exact bytes (`src/validator/gate.ts:292-297`, `:468`). It compiles that result itself
  (`src/engine/compile.ts:222-261`).
- It opens a demo-host session on the plugin from the project (Phase 5). For each demo segment it:
  - resets the plugin to its known state and applies the segment's entry state, off camera;
  - records one take through the capture controller (Phase 9) while the host plays the segment's schedule;
  - writes a structured **execution log** and records the take's three files in the project (Phase 4).
- It owns:
  - the run's modes: dry run, one segment, the complete file, resume and re-run;
  - the error categories, the retry rules and the cleanup after a failure;
  - pause and abort;
  - the run lock, the run record, the progress events and crash recovery (R28).
- Phase 10 closes Milestone 2 (plan §21 :1044-1051). A hand-written Profundum reference file, replayed five times,
  gives five valid recordings whose plugin audio nulls to at most −80 dB pair by pair, with logs that are equal apart
  from the run-variable members this spec names.

**What the engine does not contain**
- No AI: no model call, no speech service, no MCP server, no network call.
- No input injection and no screen position. Every action goes through the host's semantic protocol: parameter IDs,
  preset IDs and MIDI.
- No knowledge of any particular plugin. Everything plugin-specific comes from the project's files: the snapshot's
  maps, the seeds in the run configuration, and the file itself.

## Scope

In scope:
1. The engine API (`src/engine/`): `run(validated-input, options)`, the modes, pause / continue / abort, and the
   progress events.
2. The two-stage gate in front of every run:
   - stage 1 validates without the plugin, before anything starts;
   - stage 2 validates with the loaded plugin's facts.
   - In both stages, a changed file is validated again before it is used.
3. The per-segment sequence:
   - session health, the reset to the baseline and its verification, the entry state and its capture;
   - resolving run-time ramp starts (R2), the take, live `load_preset`, markers, finishing the take;
   - promoting the files and recording them.
4. The execution log (`urn:krate-demo:execution-log:v1`), which embeds the capture record by `$ref`
   (`urn:krate-demo:capture-record:v1`); the run record embeds each ended host session's record by `$ref`
   (`urn:krate-demo:host-session:v1`, FR-034).
5. Error categories, failure handling (FORMAT.md's failed-action rule, plus entry-state failures per R10), cleanup,
   and retries of safe operations.
6. Jobs (R28): the run lock, the run record, the run event log, crash recovery and resume.
7. The `run-configuration.json` project file (`urn:krate-demo:run-configuration:v1`).
8. The CLI: `krate-demo run` replaces the Phase 7 "not implemented" exit, with dry run, segment selection, resume,
   and pause and abort from the terminal.
9. Two reference demo files kept as fixtures:
   - Profundum, for the Milestone 2 lane;
   - the fixture plugin, for the determinism and re-run cases of lane C10 (SC-003, SC-019). They open the fixture's
     real editor window on the desktop, so they are lane cases, never agent-run.
10. `PluginInfo` gains the plugin's `tailSamples`, so that stage 2 can pass the plugin facts that
    `src/validator/timeline.ts:20-30` reads.

Non-goals:
- Presentation actions, including page selection (Phase 12). The gate already refuses them:
  - `select_page` → `action_not_supported` while `HOST_PROFILE.pageSelection` is `false`
    (`src/validator/host-profile.ts:14-28`, `src/validator/semantic-host.ts:112-136`);
  - `presentation` without an accepted schema → `presentation_unavailable`.
- Narration, voice files, subtitles, titles, assembly and export (Phases 14, 15). The engine produces only the raw
  per-segment recordings.
- Visible-change checks of the editor. The engine passes an empty `visibleChanges` to `capture.finish` (DS9): it
  cannot know which control is on screen without plugin knowledge. A later phase that knows the page can fill them.
- Any change to the native demo host, the fixture plugin or a plugin. No C++ is planned in this phase.
- A long-running daemon or a job queue. A job is one `krate-demo run` process, and the lock admits one per project.
- macOS or Linux anything.

## Decisions this spec makes (DS)

- **DS1, paths: the per-segment layout of Phase 4, not the roadmap's single `execution/execution-log.json`.**
  - Why: Phase 4 fixed one `execution-log` per demo segment at `execution/segments/<key>/execution-log.json`
    (`src/project/kinds.ts:72-78`; Phase 4 DS5 :139-147, FR-097). The roadmap line (:1312) predates that. It is read
    as "the execution log" and kept per segment.
  - **The lock:** `execution/run.lock`.
  - **Per run,** `execution/runs/<runId>/`:
    - `run-record.json` and `run-events.jsonl`;
    - `host-sessions/<n>/`, the `recordDir` and `workDir` of the n-th host session (`host-session.json` lands there,
      `src/host/session-record.ts`).
  - **Per attempt,** `execution/segments/<segmentId>/attempts/<attemptId>/` holds:
    - **`capture-record.json`**, the record path passed to the capture controller;
    - **`capture-log.jsonl`**, the take-log path passed to it. These are the two paths Phase 9 FR-066 requires this
      spec to name;
    - `screen-recording.mkv` and `plugin-audio.wav`, the video and WAV paths passed to it;
    - `execution-log.json`, this attempt's log.
  - **A completed attempt is promoted:**
    - the video and the WAV are renamed to `media/segments/<segmentId>/screen-recording.mkv` and
      `.../plugin-audio.wav`;
    - the log is written to `execution/segments/<segmentId>/execution-log.json`;
    - all three are recorded in the project (DS13).
  - **A failed attempt promotes and records nothing.** A segment's earlier completed triple stays as it was.
  - The attempt directories are kept as evidence. Phase 4's `forget` (FR-098) does not touch them.
- **DS2, a two-stage gate.**
  - **Stage 1, before anything starts.** The full `validateDemo` runs on the demo bytes with the run configuration
    (DS3) and no plugin facts. If it fails:
    - no lock is taken, no host or recorder is started and nothing is written;
    - the report is printed and the exit code is 1.
  - **Then, in order:**
    1. Take the lock.
    2. Check that the project's inputs are current and that the plugin bundle's SHA-256
       (`src/metadata/bundle-hash.ts:43`) equals `plugin-build.json`'s `bundleSha256`. Otherwise the run fails with
       `precondition_failed` (`input_not_current` or `plugin_build_changed`) before any host.
    3. **Run-level capture preflight.** `capture.preflight(env)` (`src/capture/index.ts:11`) runs once. Without a take
       it checks the tools only, and the only category it can raise is `recorder_unavailable`
       (`src/capture/controller.ts:499-520`, its `t === null` path). A failure ends the run as
       `precondition_failed(recorder_unavailable)` with no host started. The other configuration categories
       (`settle_too_short`, `host_not_realtime`, `size_mismatch`, `window_off_output`, `slate_unsupported`) can only be
       raised by `capture.start`, which repeats the preflight per take (`controller.ts:376-377`) and then checks the
       session and the editor (`controller.ts:384-457`). Those arrive with a session up and go through the FR-042
       cleanup (FR-047).
    4. Open the host session and load the plugin.
  - **Stage 2.** `validateDemo` runs again, with `pluginFacts` taken from the loaded plugin: `pluginInfo().buses` and
    the new `tailSamples` (FR-008).
    - A failure shuts the host down before any `process.start`, editor or recorder, and the run fails with
      `validation_failed`.
    - `compile` takes only the stage-2 `ValidatedDemo`.
  - **Recording the report.** `run` writes and records the stage-2 report as the project's `validation-report`. It
    uses `validate`'s steps 4 to 6 (`src/cli/validate.ts:75-118`): first `demo-file`, then the report. This happens
    before any replay kind is recorded, so FR-100's gate holds for what follows. Then the replay entries of segments
    no longer in the file are forgotten (FR-070), before the first segment.
  - **A changed file.** Before each take, `demo.json` is hashed again. A hash that differs from the validated one
    stops the run with `precondition_failed(demo_file_changed)` (DS6) before the take starts, so that segment and every
    later one do not run.
    That is "a file changed after its last validation is validated again before anything else happens": the next run
    begins at stage 1.
- **DS3, `run-configuration.json`: a hand-written project file, not a new artifact kind.**
  - Schema `urn:krate-demo:run-configuration:v1`. Members:
    - `process`: `sampleRate`, `blockSize`, `channels`;
    - `capture`: Phase 9's `CaptureConfigurationInput`, where `videoSize` is required (`src/capture/types.ts:26-31`);
    - `seeds` and `zoomSeed`: plugin data in the shape of `SeedFile` / `ZoomSeedDescriptor`
      (`src/host/types.ts:18-24`), such as lane C9's Profundum update-state seed (lane-c9-takes.json:58-61);
    - `retries`: an integer 0..3, default 1;
    - `audibleWindowMs`: an integer >= 0, default 250 (user ruling 2026-12-19; DS9, FR-074). It is per-project data: the
      demo-file schema and FORMAT.md do not change.
  - **`run` requires it.** `capture.videoSize` is required (`src/capture/types.ts:26-27`) and no command-line option
    carries a capture configuration (DS11), so the file is the only source. A missing, unreadable or schema-invalid
    file is refused by `run` (and by a dry run) as a usage error, exit 2, naming the file path and, for an invalid
    file, the JSON Pointer of the first schema error (FR-009). No lock is taken and nothing starts.
  - **`validate` reads it too** (a change to `src/cli/validation-inputs.ts:80-115`), so `validate` and `run` validate
    under the same configuration. When the file is absent, `validate` alone falls back to
    `DEFAULT_RUN_CONFIGURATION` (`src/validator/host-profile.ts:33`), as it does today; `run` never runs on that
    fallback, so whenever a run proceeds both commands have used the file's `process` member. A present but unreadable
    or invalid file is refused by `validate` through its existing input-failure path (`failureLine`, exit 1,
    `src/cli/validate.ts:123-125`), naming the file and the pointer.
  - **Not a project kind.** Its bytes are hashed into every execution log (`runConfigurationSha256`). Resume treats a
    segment whose log names another hash as not done (FR-055).
  - **The host executable** comes from `--host <exe>`, as `metadata` takes it (`src/cli/usage.ts:13-14`).
- **DS4, the per-segment sequence.** Each step is an engine call on `HostAdapter` (`src/host/index.ts:32-55`) or
  `CaptureController` (`src/capture/index.ts:9-23`).
  1. **Session.** A live session is reused. After a `host_failed`, a new session is opened.
  2. **Loop stopped.** The engine makes sure the host loop is stopped (Phase 9 DS2: the controller starts and stops
     the loop on the WAV).
  3. **Reset.** `resetToKnownState()` applies the baseline, which is the state after load (`src/host/adapter.ts:288`;
     Phase 5 FR-145). It is verified: `captureState()` is hashed and must equal the baseline's hash. The baseline is
     per session (user ruling 2026-12-19): each session's own post-load state. Its SHA-256 is recorded in every
     execution log of that session as `entry.baselineSha256` and stays in the deterministic view (DS12), so a drift
     between runs or sessions is a named difference (FR-076).
  4. **Entry.**
     - The entry preset is applied with `loadPreset` (`adapter.ts:277`).
     - The entry parameters are applied with `setParameter` in listed order. They are queued while the loop is
       stopped and flushed by `captureState()` (Phase 5 FR-143, FR-144).
     - The resulting state blob is the segment's **captured entry state**. It goes into the execution log as base64
       with its SHA-256 (roadmap :1308).
  5. **Run-time ramp starts (R2), off camera.** A span opened by a clearing action has ramps with `fromAtRunTime`
     (compile.ts:27, `spans` :41). Each such start value is found before the take, as follows.
     - **Why reading in the stopped state is exact.** The window rule `transition_crosses_state_change` (Phase 7
       DS6) guarantees that no transition runs when a clearing action happens. So the plugin state just before a
       clearing action is the entry state plus the resting value of every earlier transition, plus every earlier
       clearing action. All of these are known from the compiled segment.
     - **For an entry-cleared span:** after the entry, the engine reads each run-time-start parameter with
       `getParameterDisplay`.
     - **For a span opened by a mid-segment action** (a `load_preset`, or an instant set of a non-automatable
       parameter), in the stopped state:
       - the engine sets the resting values;
       - it applies the clearing action;
       - it flushes with `captureState()`;
       - it reads the start values.
     - It then resets to the baseline and applies the entry again (steps 3 and 4).
     - **The expansion.** Every span is expanded with its read start values, with `firstTransition` continuing from
       the span's index, as `compile.ts:216-219` asks. Every `from` is known before the take, so no upload during the
       take needs a read. This also covers a ramp at the same cursor as its clearing action, which a read during the
       take could never meet. That case is the `bass_morph` segment of `tests/fixtures/demo-files/profundum/demo.json`.
     - **The pieces.** The content schedule is cut into pieces at each live must-complete action (in this phase only
       `load_preset`; `select_page` and `presentation` are refused at stage 1). Piece 0 holds the scheduled items of
       every action before the first live action in file order; piece k+1 holds those of the actions after live action
       k and before live action k+1. The items of an action stay in that action's piece even when they sound later
       (an earlier note's note-off, a pattern's later notes). Why: FORMAT.md's failed-action rule says "the segment
       stops at the failed action, and its later actions do not run" (`authoring/FORMAT.md:751`), and a live
       action fails only at its deadline (step 7), when a schedule uploaded whole would already have applied the next
       action, which may sit exactly `settleMs` later (`FORMAT.md:740-741`). With pieces, nothing that follows a live
       action in file order is resident in the host until that action has completed. Phase 10 has no concurrent-class
       action (the class holds only presentation actions, `FORMAT.md:656`), so every item of a later piece sits at
       least `settleMs` after the live action that precedes it: the first later fixed-time action does
       (`settle_too_short`, `src/validator/timeline.ts:281-287`), and the cursor never moves back.
  6. **Start the take.**
     - The editor is opened (`host.presentation.openEditor(title)`, `src/host/types.ts:286-289`) with the title
       `Krate Demo <attemptId>`. A rejection is FR-071's `editor_unavailable(open)`.
     - `capture.start(TakeRequest)` is called with the four paths of DS1 and `takeId = attemptId`.
     - Piece 0 is uploaded at `contentStartSample` (`uploadSchedule(items, {atSample})`).
  7. **Live actions.** A `load_preset` action is issued with `loadPreset` once the host's processed sample count
     (`stats()`) reaches the action's sample.
     - It is late if it is issued more than 50 ms after its sample.
     - It fails if it has not completed within `settleMs` of its sample (Phase 7 DS8's must-complete class).
     - Once it has completed, the next piece is uploaded at once. Every item keeps the absolute sample it would have
       had in a single upload (`contentStartSample` + its compiled sample, FR-024). The host refuses an upload whose
       base is less than one block ahead of its loop (`schedule_in_past`, `apps/krate-demo/host/src/schedule.cpp:279-286`). Such a
       refusal means the action completed too late for the next action to be placed on its sample, which FORMAT.md's
       must-complete class counts as not finished in time (`FORMAT.md:661-662`).
     - Each of the three (late, not completed within `settleMs`, next piece refused) is `action_failed` at the live
       action's path. The engine then uploads nothing more, and the cleanup (FR-042) clears the schedule before it
       releases the notes.
  8. **Markers** take their effective times (Phase 7 DS8, the delayable class) and go into `TakeContent.markers`.
  9. **Finish.** `capture.finish(TakeContent)` is called with:
     - `contentEndSample` = `contentStartSample` + the segment's `durationSamples`;
     - the markers;
     - `audibleIntervals`: for every note, `[noteOn, min(noteOff, noteOn + audibleWindowMs))`, clipped to the content;
       empty when `audibleWindowMs` is 0 (DS9, FR-074);
     - `visibleChanges` empty.

     Then, with the loop stopped, the after-take readbacks of DS5 are made, and the editor is closed
     (`presentation.closeEditor()`, `src/host/types.ts:290`). A close that rejects is FR-071's
     `editor_unavailable(close)`.
  10. **Write and record.** The engine writes the attempt's execution log. When the take is complete, it promotes and
      records (DS1, DS13).
- **DS5, before and after values.**
  - **Before:** read with `getParameterDisplay` (value and display string) in the stopped state, after the entry
    (or, for a span, at the point of DS4 step 5), at a moment when no earlier transition of that parameter is
    pending. The only exception is a transition whose start is the resting value of an earlier transition in the same
    segment. Its before value is that resting value, marked `derived`.
  - **After.** The host reports no value when a transition completes: `schedule.applied` carries only transition
    indices (`completedTransitions: readonly number[]`, `src/host/types.ts:265`), and the adapter matches indices
    only (`src/host/adapter.ts:565-569`). So the after value is built from two sources, each named:
    - **`after`, every transition:** the transition's resting value (`ResolvedTransition.restsAt`,
      `src/validator/timeline.ts:39`: an immediate's `value`, a ramp's `to`, a sweep's `to` for odd `halfCycles` and
      `from` for even, :153), with `source: 'scheduled'`, `valueString: null`, and `confirmed`: `true` when a
      `schedule.applied` event of the take lists the transition's index in `completedTransitions`, `false` otherwise.
      Two transitions of one parameter therefore get two different after values, each its own.
    - **`after.readback`, observed:** once the take has finished with the loop stopped (DS4 step 9), the engine reads
      `getParameterDisplay` (`src/host/index.ts:48`, `{value, valueString}`, `src/host/types.ts:195`) for every
      parameter a transition changed in the segment. The read is attached, with `source: 'read_after_take'`, only to
      the transition that is that parameter's last change in the segment: no later transition of it and no later
      clearing action (a `load_preset`, or an instant set of a non-automatable parameter that clears it). An earlier
      transition of the same parameter carries no readback, because a read after the take shows the later value.
      A parameter whose last change is a clearing action gets no readback on any transition.
    - A readback whose value differs from the scheduled resting value is logged as it is, with no tolerance and no
      verdict: a stepped or quantised parameter may legitimately read back another value.
    - A take that did not complete makes no readback; its transitions carry `after` with `confirmed` as observed.
  - The roadmap's "where available" (roadmap :1301) and plan §18's "parameter values before and after changes where available"
    (plan :906) are met by these markers: every `set_parameter` and `sweep_parameter` has both values and names where
    each came from, and an observed after value exists wherever a read can see it.
- **DS6, error categories (closed list).** Plan §18 asks for "clear error categories" (plan :911); add. §11 asks for an
  explicit "Editor unavailable" error and errors that carry enough to decide whether to retry, skip, revise or abort
  (plan :1798, :1805).
  - `validation_failed`: stage 1 or 2.
  - `precondition_failed`, with exactly one reason from this closed list:
    - `input_not_current`, `plugin_build_changed`, `bundle_missing`, `host_start_failed`;
    - `lock_held`;
    - `demo_file_changed`: the bytes of `demo.json` differ from the validated bytes before a take (DS2, FR-006);
    - the six Phase 9 configuration categories `recorder_unavailable`, `host_not_realtime`, `size_mismatch`,
      `window_off_output`, `settle_too_short` and `slate_unsupported`.
  - `entry_state_failed`: R10, the reset or the entry could not be applied or verified.
  - `action_failed`: FORMAT.md's rule.
  - `capture_failed`, with a non-configuration Phase 9 category (`src/capture/types.ts:9-14`; DS7).
  - `host_failed`, with the session outcome `crashed`, `hung` or `killed` (`src/host/types.ts:299`); retried on a new
    session (DS7).
  - `editor_unavailable`, with the reason `open` or `close` (FR-071; the host error name `editor_unavailable`,
    `src/host/errors.ts:9`).
  - `artifact_write_failed`.
  - `engine_defect` (user ruling 2026-12-19, plan Q1): an error outside every expected set, the engine's own bug (for
    example a `CaptureRefusal` from `start`, a transition-count mismatch, a non-host-end `HostAdapterError` on piece
    0). The FR-042 cleanup runs, then `host.abort()`; it is never retried and never reported as `host_failed`.
  - `aborted`.
  - `interrupted`: set during crash recovery, for a run whose process died.

  What each category does to the run (the run record's `state` and the exit code of FR-062):

  | Category | Scope | Run `state` | Exit code |
  |---|---|---|---|
  | `validation_failed`, stage 1 | ends the run; no lock, no run record | (none written) | 1 |
  | `validation_failed`, stage 2 | ends the run | `failed` | 1 |
  | `precondition_failed(lock_held)` | refuses the run; no lock taken, no run record of its own | (none written) | 6 |
  | `precondition_failed(<any other reason>)`, before the first segment or later (`demo_file_changed`, a configuration category from a later take) | ends the run; the segment it is raised in and every later one are `not_run` | `failed` | 6 |
  | `entry_state_failed`, `action_failed`, `capture_failed`, `host_failed` (after its retries, DS7), `editor_unavailable(open)`, `artifact_write_failed`, `engine_defect` | ends the segment; later segments run (a refusal of FR-070's `forget` is the one `artifact_write_failed` that ends the run, before any segment) | `failed` at the end | 4 |
  | `editor_unavailable(close)` after a completed take | a warning; the segment stays completed, the session is ended (FR-071) | unchanged | unchanged |
  | `aborted` | ends the run | `aborted` | 5 |
  | `interrupted` | written by a later run's recovery into the dead run's record | `interrupted` | (none: the process died) |

  A run with several outcomes exits with the first that applies of 5, 6, 1, 4, 0. The run-record contract carries the
  category in this form: `category` (the DS6 name) and, for `precondition_failed`, `capture_failed`, `host_failed` and
  `editor_unavailable`, `reason` from the matching closed list.
- **DS7, retries: only for operations that are safe to repeat.**
  - **What a retry is:** a re-run of the whole segment from its entry state, in a new attempt. It is counted against
    `retries`.
  - **Every Phase 9 category has exactly one class.** `FailureCategory` has 26 names (`src/capture/types.ts:9-14`).
    They split into four disjoint groups whose union is the whole type: retried (13: the 12 below and `host_failed`),
    never retried (6), configuration (6), and the one DS6 map of its own (`aborted`). The classification is one
    `Record<FailureCategory, …>` in the engine, so `tsc --noEmit` fails on a category Phase 9 adds without a class, and
    SC-012 iterates every member (FR-072).
  - **Retried (12 capture categories; `host_failed` is the 13th, below):** the transient capture categories `recorder_start_timeout`, `recorder_stalled`, `recorder_exited`,
    `recorder_killed`, `frames_dropped`, `slate_not_found`, `slate_late`, `duration_implausible`, `latency_drift`,
    `window_not_visible`, `ui_not_updating` and `content_uniform`. `recorder_killed` is FFmpeg not quitting within
    `quitGraceMs` (Phase 9 FR-013, `specs/krate-demo-phase9/spec.md:318-320`, table :602): the same kind of recorder
    misbehaviour as `recorder_exited` and `recorder_stalled`, which a fresh attempt from the entry state repeats
    safely.
  - **Never retried (6), as `capture_failed(<category>)`:**
    - `audio_invalid`, `audio_clipped`: the plugin's audio itself, which a repeat of the same schedule reproduces;
    - `window_closed`, `window_resized` and `window_moved`: someone acted on the window, and the run should not fight
      them;
    - `output_unreadable`: the finished file fails ffprobe or has a size other than `videoSize` (Phase 9 FR-044,
      FR-037, `spec.md:609`, :692-693). That points at the configuration or the recorder build, which a repeat does not
      change, and a retry would spend a full take to reproduce it.
  - **Configuration (6), never retried:** `recorder_unavailable`, `host_not_realtime`, `size_mismatch`,
    `window_off_output`, `settle_too_short`, `slate_unsupported`. They end the run as `precondition_failed(<category>)`
    (FR-047).
  - **Retried, `host_failed` (user ruling 2026-12-19):** a take that ends `host_failed` (`crashed`, `hung` or `killed`)
    is DS6's `host_failed(<outcome>)`. It is retried on a new session from the entry state (DS4 step 1), counted
    against `retries`, exactly as any retried category. A deterministic crash therefore costs one more take per allowed
    retry and still ends `host_failed(<outcome>)`, with every attempt kept (FR-044, FR-045).
  - **Mapped by DS6:** a take that ends `aborted` is the run's abort or pause (DS8). It is not retried.
  - **Never retried either (not capture categories):** `entry_state_failed`; `action_failed`, so that the run follows
    FORMAT.md's rule exactly; `editor_unavailable` (FR-071); `artifact_write_failed`; `engine_defect` (user ruling
    2026-12-19: an engine bug is not transient).
  - **No protocol-level retries.** A request that times out is a hang under Phase 5 FR-112 / DS11, and it is not
    repeated.
- **DS8, pause and abort.**
  - The engine API has `pause()`, `continue()` and `abort(reason)`.
  - The CLI binds:
    - the line commands `pause`, `continue` and `abort` on stdin (each followed by Enter; no raw mode);
    - SIGINT (Ctrl+C) and SIGBREAK (Ctrl+Break) to `abort`.

    Node v24 docs (https://nodejs.org/docs/latest-v24.x/api/process.html, "Signal events", read for v24.24.0): on
    Windows SIGINT comes from Ctrl+C unless raw mode is on, SIGBREAK from Ctrl+Break, and SIGTERM is not supported.
  - **Pause** works as follows (user ruling 2026-12-19; FR-075):
    - it ends the current take as `aborted` (the take cannot be used), runs the cleanup and waits;
    - `continue` re-runs that segment from its entry state, in a new attempt that does not count as a retry;
    - between segments, pause simply waits.
  - **Abort** runs the cleanup, marks the run `aborted` and exits.
- **DS9, the content handed to the capture controller.**
  - **Audible intervals** come from the notes alone, with no plugin knowledge. Phase 9's audio check needs every 50 ms
    window inside an interval to be above `audioFloorDbfs` (−60 dBFS by default; `src/capture/verify.ts:465-505`,
    `src/capture/configuration.ts:39`).
    - **The window is run-configuration data (user ruling 2026-12-19; FR-074).** `audibleWindowMs` (DS3), default 250,
      anchors each note's interval at its onset: `[noteOn, min(noteOff, noteOn + audibleWindowMs))`. 0 means no audible
      intervals at all, which skips Phase 9's audio check for the project; a slow-attack or drone patch sets 0 or a
      longer window. No change to the demo-file schema or FORMAT.md.
    - The interval of a note is capped at `audibleWindowMs`, so a long release or a deliberate fade under a held note
      is not tested.
    - With a non-zero window, a note that stays silent for its first `audibleWindowMs` makes the take fail
      `audio_invalid`, which is not retried. A silent note in a demo is a defect of the file or of the plugin, and the
      recording would not show what the file says.
  - **Visible changes are empty.** With an empty list, Phase 9 skips the UI pass
    (`src/capture/controller.ts:790-800`).
- **DS10, jobs (R28).**
  - **The lock.** `execution/run.lock` is created exclusively, with flag `wx` (EEXIST when it exists; `@types/node`
    24.19.5 `fs.d.ts:3750`). It holds `urn:krate-demo:run-lock:v1`: `runId`, `pid`, `startedAt` and the command
    line.
  - **Who refuses while a live lock is held:** `run`, `validate` and `metadata`. Each refuses with
    `precondition_failed: lock_held`, naming the lock file and the pid, and exits 6 (FR-053, FR-062). Today `validate`
    and `metadata` exit only 0, 1 or 2 (`src/cli/validate.ts:66-125`, `src/cli/metadata.ts:130-182`); code 6 is new to
    them and means only this refusal.
  - **A stale lock.** A lock is stale when `process.kill(pid, 0)` throws ESRCH: signal 0 tests whether the process
    exists (Node v24 process docs, `process.kill`). Then:
    - the lock's run is marked `interrupted` in its run record;
    - its unfinished attempt directories are named `interrupted` in the record;
    - the lock is removed and the new run proceeds.
    - If the pid now belongs to an unrelated live process (pid reuse), the lock is not stale. The refusal names the
      lock file, so the user can delete it.
  - **The run record** (`urn:krate-demo:run-record:v1`) is rewritten atomically (write to a temporary file, then
    rename; rename replaces the target, `fs.d.ts:766-770`) at every state change. It holds:
    - `runId`, `pid`, `mode` and `state` (`running`, `paused`, `completed`, `failed`, `aborted`, `interrupted`);
    - per segment, the outcome, the attempts and the category (DS6 form);
    - `hostSessions[]`: per host session, its number, its `recordDir` (DS1) and, once the session has ended, its
      host-session record embedded by `$ref` (`urn:krate-demo:host-session:v1`); for a session still alive at the end
      of the run, also `cleanup`, FR-042's steps in the execution log's form (optional, so `schemaVersion` stays 1 and
      earlier records still validate). A session outlives the attempts it
      serves (DS4 step 1), so its record lands here, in the record that is rewritten at every state change, and never
      in an execution log that has already been written and recorded;
    - `forgotten[]`: the replay entries FR-070 removed from the manifest;
    - the findings, in the RunTimeFinding form;
    - the warnings.
  - **Progress events** (`urn:krate-demo:run-event:v1`, one JSON object per line in `run-events.jsonl`, also emitted on
    the engine's listener):
    - run level: `run_started`, `gate_passed`, `host_started`, `run_ended`;
    - segment level: `segment_started`, `entry_applied`, `segment_ended`;
    - take level: `take_started`, `take_finished`;
    - action level: `action_started`, `action_ended`;
    - control: `retry_scheduled`, `paused`, `continued`.
  - **Crash recovery and resume.** Before Phase 10 code runs again after a crash, Phase 9's job object has already
    killed the recorder and the host with the dead Node process (Phase 9 spec :332, :923; `src/host/launcher.ts` spawns
    the host non-detached). `--resume` then runs only the segments that have no current completed triple (FR-055).
- **DS11, modes and the command line.**
  `krate-demo run <projectDir> --host <exe> [--dry-run] [--segment <id>]... [--resume]`
  - **Dry run:** stage 1, then `compile`, then a printed outline. No lock, no host, no recorder, no write.
  - **`--segment`** runs the named segments only, each from its entry state. Running segment N alone is the roadmap's
    "re-run a segment from a known state".
  - **No flag** runs the complete file.
  - **`--resume`** is described in DS10.
  - `--dry-run` cannot be combined with `--resume`: that is a usage error.
  - `--resume` cannot be combined with `--segment` either: a usage error, exit 2 (user ruling 2026-12-19; FR-077).
    `mode` stays one of `full`, `segments`, `resume`.
- **DS12, the execution log and its deterministic view.**
  - The log's members are listed in the Contracts section.
  - **The deterministic view** is the log minus a closed list of run-variable members (user ruling 2026-12-19: this
    list, no wider and no narrower; `outcome`, check names, verdicts and bars stay compared, and so do
    `entry.baselineSha256` and `runConfigurationSha256`, FR-076):
    - wall-clock times;
    - `runId`, `attemptId`, `takeId` and `attempt` (the attempt number differs when one run needed a retry);
    - `hostSessionNumber` (a run that lost a session numbers the later ones differently);
    - absolute host samples (only content-relative samples stay);
    - every action's `live` sub-object, which holds the run-variable facts of a live action as a whole: its issue
      sample, its issue and completion wall times and its lateness (FR-025). A live `load_preset` lands on whichever
      block the poll meets, so these differ run to run by design; its content-relative compiled `sample` stays;
    - for an action that has a `live` sub-object, and for no other, the `sample` of its `started` and `ended` records:
      they repeat the measured issue and completion samples (user ruling 2026-12-24, lane C10). A scheduled action's
      `started.sample` and `ended.sample` stay compared;
    - from the embedded capture record (`contracts/capture/capture-record.schema.json`, required members): `takeId`,
      `failures`, `warnings`, `tools`, `recorder`, `host`, `files`, `content`, `slates`, `latency`, `markers`,
      `audio`, `notificationState`, `outputIdx`, and in each `checks` entry its `message` and `measured`. What stays is
      `schemaVersion`, `outcome`, `category`, `configuration`, `bars`, and each check's `name`, `pass`, `category` and
      `bar`: the check list and its bars are the same for every take of a valid run;
    - `hostEvents[]` wall times and the host's pid (the events themselves and their order stay);
    - media hashes;
    - paths that contain a `runId` or an `attemptId`.
  - "The logs are equal apart from timestamps" (roadmap :1317) is tested on this view. The closed list is a constant
    in the code and is printed by the lane. It is wider than timestamps alone; the Review notes put that reading to the
    grill.
- **DS13, project recording.** After stage 2, `run` records `demo-file` and `validation-report`. Then, per completed
  attempt, it records `screen-recording`, `plugin-audio` and `execution-log` for the segment key, with
  `ProjectManager.record` (`src/project/index.ts:65-73`). FR-100's gate supplies `gatedBy`. The order is media first,
  then the log, so a log never names media that has not been recorded.
- **DS14, determinism scope.**
  - **What is compared:** the plugin audio inside each take's content interval, aligned at `contentStartSample`.
  - **Where the content starts:** on a whole second of the host's sample clock (Phase 9 FR-021 amendment A-12, user
    ruling 2026-12-24), so every take of a demo starts its content at the same sample.
  - **What may differ per take and is recorded:** the audio before the content start and the transport position.
  - **The reference file** keeps away from sources whose output depends on wall time or a seed. It leaves Profundum's
    Motion Source Off (`plugins/profundum/MANUAL.md:405`), Field Motion Depth at 0 % (:325) and Cycle Retrigger On
    (:414), and it does not use the free-running Morph Mod Cycle (:461). The lane's null is what proves it.
  - **A live action sits in silence.** A live `load_preset` is applied by an RPC on whichever block the engine's poll
    meets (FR-025), not on a scheduled sample, so its landing block differs per run. The reference files place every
    mid-segment `load_preset` where the plugin is silent: every earlier note's note-off plus the release allowance of
    `releaseModel` (`src/validator/timeline.ts:20-30`, from the plugin's `tailSamples`) and every earlier transition's
    end lie before the preset's cursor, and the next note starts no earlier than `settleMs` after it (FORMAT.md's
    settle rule already demands that). The README shows this per live action, line by line. No window is cut out of
    the null: SC-001 and SC-019 compare the whole content interval, and `null.mjs` prints each live action's silent
    window so a reader can see where the jitter fell.

## Existing repo pieces (verified 2026-12-19 at `aade76f88`)

| File | Lines | Reuse or change |
|---|---|---|
| `apps/krate-demo/src/engine/index.ts` | 12-21 | Change: `ExecutionEngine` gains `run`, `pause`, `continue`, `abort`, `onEvent`. Its doc comment's rule (operations take `ValidatedDemo`, call `compile` themselves) is kept (R11) |
| `apps/krate-demo/src/engine/compile.ts` | 26-49, 210-261 | Reuse unchanged: `compile`, `CompiledSegment` (`entry`, `transitions`, `spans`, `midi`, `liveActions`, `markers`) |
| `apps/krate-demo/src/engine/failure.ts` | 1-69 | Reuse: `failureOutcome` applied to every `action_failed`; entry-state failures are handled beside it (R10) |
| `apps/krate-demo/src/engine/errors.ts` | 5 | Change: `EngineErrorName` gains the DS6 names that are thrown |
| `apps/krate-demo/src/validator/gate.ts` | 292-304, 430-468 | Reuse: `validateDemo`, `ValidatedDemo`, `ValidationContext`, `isIssued` |
| `apps/krate-demo/src/validator/findings.ts` | 24-27 | Change: `RunTimeFinding.ruleId` becomes `'action_failed' \| 'entry_state_failed'` |
| `apps/krate-demo/src/validator/host-profile.ts` | 30-39 | Reuse: `RunConfiguration`, `DEFAULT_RUN_CONFIGURATION`, `PluginFacts` |
| `apps/krate-demo/src/validator/timeline.ts` | 20-30 | Reuse: `releaseModel` reads `pluginFacts.tailSamples` |
| `apps/krate-demo/src/host/index.ts` | 32-55 | Reuse: `HostAdapter` (every engine call) |
| `apps/krate-demo/src/host/adapter.ts` | 232, 277, 288, 352, 364, 400, 686 | Change at :232: `pluginInfo()` carries `tailSamples` from `plugin.load`. The rest is reused |
| `apps/krate-demo/src/host/types.ts` | 18-24, 32-40, 176-192, 286-299 | Change: `PluginInfo` gains `tailSamples: string`. The rest is reused |
| `apps/krate-demo/src/host/protocol.ts` | 110 | Reuse: `WirePluginLoadResult.tailSamples` (already on the wire) |
| `apps/krate-demo/src/capture/index.ts`, `types.ts` | 9-23; 9-14, 26-54 | Reuse: `CaptureController`, `TakeRequest`, `TakeContent`, `FailureCategory` |
| `apps/krate-demo/src/capture/verify.ts` | 465-505 | Reuse: the audio check DS9 feeds |
| `apps/krate-demo/contracts/capture/capture-record.schema.json` | 1-5 | Reuse by `$ref` |
| `apps/krate-demo/contracts/host-session/host-session.schema.json` | whole | Reuse by `$ref` |
| `apps/krate-demo/src/project/kinds.ts` | 65-92, 155 | Reuse: the three replay kinds, `expectedPath` |
| `apps/krate-demo/src/project/index.ts` | 65-73 | Reuse: `record`, `status` |
| `apps/krate-demo/src/metadata/views.ts`, `bundle-hash.ts` | 24; 43 | Reuse: `adapterMaps(snapshot)`, `bundleSha256` |
| `apps/krate-demo/src/cli/run-gate.ts` | 12, 31-32 | Change: the "replay not implemented yet" line constant (:12) and its exit-3 path (:31-32) are replaced by the engine |
| `apps/krate-demo/src/cli/run.ts`, `usage.ts`, `help.ts` | 15, 17-22, 67; 17; 14 | Change: `ExitCode` (run.ts:15) gains 4, 5, 6 and drops 3 for `run`; `CliIo` (:17-22) gains the stdin-line and signal seams (FR-073); `run` is dispatched at :67; `RUN_USAGE` (usage.ts:17); the help line (help.ts:14) |
| `apps/krate-demo/src/cli/validation-inputs.ts` | 42-57, 80-115 | Change: reads `run-configuration.json`; the lock check |
| `apps/krate-demo/src/cli/validate.ts`, `metadata.ts` | 66-125; 130-182 | Change: refuse while a live lock is held, exit 6 (today's exits are 0, 1, 2 only) |
| `apps/krate-demo/src/project/index.ts`, `forget.ts` | 8-11, 70; 17 | Reuse: `ProjectManager.forget(ref: ArtifactRef)` for FR-070 |
| `apps/krate-demo/src/host/errors.ts` | 9 | Reuse: the host error name `editor_unavailable` (FR-071) |
| `apps/krate-demo/host/src/schedule.cpp` | 279-286 | Reuse unchanged: the `schedule_in_past` refusal that FR-025 maps |
| `apps/krate-demo/tests/unit/host-api-types.test.ts` | whole | Pattern: a type-level test compiled by `npm run typecheck` (`tsconfig.json` includes `tests`), for SC-023 |
| `specs/krate-demo-phase3/evidence/system-listing.mjs` | 1-7 | Reuse: the protected-root listing and comparison of SC-016 |
| `apps/krate-demo/tests/unit/run-gate-cli.test.ts` | 21, 22, 73, 117 | Change: the `RUN_LINE` constant (:21) and the exit-3 expectation (:73) go; `RUN_USAGE` (:22) takes FR-061's line. The "reaches no host module" assertion (:117) is narrowed to the stage-1 path |
| `apps/krate-demo/authoring/FORMAT.md` | 690-694, 746-758 | Change: the Failed actions subsection gains `entry_state_failed`. The demo-file schema is unchanged (no member of the file changes) |
| `apps/krate-demo/tests/unit/format-doc.test.ts` | 417 | Change: also pins `entry_state_failed` |
| `apps/krate-demo/tests/helpers/fake-host*.ts`, `fake-recorder.ts`, `fake-capture-tools.ts`, `temp-dir.ts`, `fixture-project.ts` | whole | Reuse: the engine's vitest cases |
| `apps/krate-demo/tests/fixtures/demo-files/profundum/` | whole | Reuse: the three R2 cases (`the_mass`, `bass_morph`, `glide_line`) |
| `apps/krate-demo/package.json` | 13 | Change: `test:contracts` adds `contracts/execution/*.test.mjs` |
| `probes/checks/no-input-injection.mjs` | 16-30 | Change: `ROOTS` adds `specs/krate-demo-phase10/evidence` |
| `tools/lint-demo-no-ai.js` | 71 | Reuse unchanged (`RECORDER_ALLOWANCE = []`) |
| `.github/workflows/demo-ci.yml` | 49 | Reuse: `orchestrator-windows` runs typecheck, lint, test, test:contracts |

## Functional requirements

### A. The gate and its inputs

- **FR-001.** Every engine operation that replays takes the demo file path, the project, the host executable and the
  run configuration. It produces a `ValidatedDemo` only through `validateDemo`, and compiles only through `compile`,
  which it calls with the stage-2 `ValidatedDemo` and never with another. No replay operation (`run`, `pause`,
  `continue`, `abort`) takes a `CompiledDemo` or a `ValidatedDemo` from its caller (R11); `compile` itself keeps its
  Phase 7 signature (`src/engine/index.ts:12-15`). Proven by SC-023. Source: roadmap :1297-1299, :2123-2124; Phase 7 plan
  :1298.
- **FR-002.** Stage 1 (DS2) runs before any lock, host, recorder or write. A file that fails it:
  - starts no host and no recorder, and writes nothing;
  - is printed with Phase 7's text rendering;
  - exits with code 1.

  Source: roadmap :1324.
- **FR-003.** After stage 1 and the lock, and before any host starts, the run checks, in order:
  - the project's inputs are current (`requireCurrentInputs`, `src/cli/validation-inputs.ts:42-55`);
  - the bundle's SHA-256 equals `plugin-build.json`'s `bundleSha256`;
  - the run-level capture preflight passes (`capture.preflight(env)`, DS2 step 3).

  A miss ends the run as `precondition_failed` with the reason `input_not_current`, `plugin_build_changed` or
  `recorder_unavailable`, with 0 host spawns and 0 recorder starts, the run record `failed` and exit 6 (DS6).
  Source: Phase 4 FR-100; S4; Phase 9 `CaptureController.preflight` (`src/capture/index.ts:11`).
- **FR-004.** Stage 2 (DS2) runs after `plugin.load` with `pluginFacts {buses, tailSamples}` from the loaded plugin. A
  failure shuts the host down (`shutdown()`) before any `process.start`, editor or capture call, and ends the run
  `validation_failed`, with the report printed. Source: Phase 7 DS17.
- **FR-005.** `run` records `demo-file` and then the stage-2 `validation-report`, written atomically to
  `validation/validation-report.json`, before it records any replay kind. Source: Phase 4 FR-100; DS13.
- **FR-006.** Before each take starts, the engine hashes `demo.json` again. A hash other than `demoSha256`:
  - stops the run with `precondition_failed(demo_file_changed)` (DS6): run record `failed`, exit 6;
  - marks that segment and every later one `not_run`;
  - starts no further take.

  The next run of the project starts at stage 1 on the new bytes (SC-006). Source: roadmap :1324-1325.
- **FR-007.** The engine never reads `demo.json` except through `validateDemo`'s input bytes, `compile`'s check
  (compile.ts:239-247) and FR-006's hash. Source: S4 ("the exact bytes it will replay").
- **FR-008.** `PluginInfo` carries `tailSamples` exactly as `plugin.load` returns it (`src/host/protocol.ts:110`). Stage
  2 passes it unchanged in `pluginFacts`. Source: `src/validator/timeline.ts:20-30`.

### B. The run configuration

- **FR-009.** `run-configuration.json` (DS3) is read and validated against `urn:krate-demo:run-configuration:v1`, with
  a check that `schemaVersion` is 1. For `run` (dry run included), a missing, unreadable or invalid file is a usage
  error, exit 2, naming the file and, for an invalid file, the JSON Pointer of the first schema error; no lock is
  taken and nothing starts. For `validate`, an absent file means `DEFAULT_RUN_CONFIGURATION`, and an unreadable or
  invalid one is refused through its input-failure path, exit 1 (DS3). Source: Contracts rule; DS3.
- **FR-010.** `validate` and `run` both validate with the run configuration's `process` member, so a report written by
  `validate` and the stage-1 report of `run` are made under the same configuration. Source: DS3.
- **FR-011.** The run configuration's `seeds` and `zoomSeed` are passed to `openHostSession` unchanged. Neither the
  engine nor the host interprets them. `krate-demo metadata` passes the `seeds` to its two host sessions as well when
  the project already has a `run-configuration.json`; without the file it seeds nothing, and an unreadable or invalid
  one is refused with exit 1 before any host starts, as `validate` refuses it (FR-009). Source: the no-plugin-knowledge
  rule; SC-016 ("every Profundum session of the lane was seeded").

### C. The engine API and the modes

- **FR-012.** `createExecutionEngine(deps)` takes its seams as data:
  - `openHost`, which defaults to `openHostSession`;
  - `createCapture`, which defaults to `createCaptureController`;
  - `validate`, which defaults to `validateDemo`, and `compile`, which defaults to `compile` (so SC-023 can observe
    which `ValidatedDemo` reaches `compile`);
  - `clock`;
  - `fs`.

  Tests inject the fakes; production injects nothing. Source: plan §18; roadmap :1300-1303.
- **FR-013.** `engine.run(request)` takes:
  - `projectDir`, `hostExe` and `mode`, where `mode` is `full`, `segments` (with ids) or `resume`;
  - `dryRun`.

  `mode` is exactly one value: a request that combines `resume` with segment ids is refused (FR-077). It resolves to the run record's final form. Source: roadmap :1304-1306.
- **FR-014.** A **dry run** does stage 1 and `compile`, and returns an outline. Per segment the outline gives the id,
  duration (ms and samples), action count, live actions, run-time start reads and markers. A dry run starts no host
  and no recorder, takes no lock and writes no file. Source: roadmap :1304, :1318.
- **FR-015.** **One segment / several segments.** With `--segment <id>`, only the named segments run, each through
  the full DS4 sequence from its entry state. An unknown id is a usage error, raised before stage 2. Source: roadmap
  :1300-1302.
- **FR-016.** **The complete file** runs every segment in file order. A failed segment does not stop the later
  segments, except for the run-ending categories of DS6: `precondition_failed` (every reason, including
  `precondition_failed(demo_file_changed)`), `aborted` and `interrupted`. Source: FORMAT.md :746-756; Phase 7 DS9.
- **FR-017.** **Re-run.** A segment run alone (FR-015) uses the same entry-state procedure as in a complete run, so its
  plugin audio equals that segment's audio in a complete run within SC-003's bar. Source: roadmap :1318-1319.
- **FR-018.** **Resume** is defined in FR-055.

### D. The per-segment sequence

- **FR-019.** Before each segment's entry, the loop is stopped and `resetToKnownState()` is called. The state that
  `captureState()` returns afterwards must hash equal to the baseline's state. Otherwise the result is
  `entry_state_failed` at `/segments/<i>` (R10), and so is a host refusal of the reset, of a state capture or of a
  run-time start read (DS4 step 5) before the take; a host that ended is `host_failed` (FR-044). The baseline is the session's own post-load state (FR-076). Source:
  DS4 step 3; Phase 5 FR-145.
- **FR-020.** The entry preset and entry parameters are applied in Phase 7 DS5's order. A refusal
  (`preset_refused`, an adapter error on a parameter) is `entry_state_failed` at:
  - `/segments/<i>/entry/presetId` for the preset;
  - `/segments/<i>/entry/parameters/<k>` for a parameter.

  Source: Phase 7 DS5; R10.
- **FR-021.** The captured entry state (DS4 step 4) is embedded in the execution log as `entry.state`
  `{ sha256, base64 }`. Source: roadmap :1308.
- **FR-022.** Every `fromAtRunTime` transition gets its start value from DS4 step 5 before the take. The engine expands
  each span with `firstTransition` continuing from the span's index, and cuts the content schedule into the pieces of
  DS4 step 5, none of which needs a read during the take. The log records, per run-time start:
  - the parameter;
  - the clearing action's path, or `entry`;
  - the value read and its display string.

  Source: Phase 7 plan :1289 (R2); compile.ts:216-219.
- **FR-023.** The editor is opened with `presentation.openEditor('Krate Demo <attemptId>')` before
  `capture.start`. The `TakeRequest` carries:
  - the four DS1 paths;
  - `takeId = attemptId`;
  - `process = {sampleRate, blockSize, channels, pacing: 'realtime'}`;
  - the run configuration's `capture` member;
  - `env`: the session environment only, never `process.env` implicitly.

  Source: Phase 9 FR-066; `src/capture/types.ts:32-48`.
- **FR-024.** Piece 0 of the content schedule (DS4 step 5) is uploaded at `TakeStarted.contentStartSample`; each later
  piece is uploaded only after the live action before it has completed. Every scheduled item's absolute sample is
  `contentStartSample` + its compiled sample, whichever piece carries it, so the pieces apply exactly the samples a
  single upload would. No item of an action that follows a live action in file order is sent to the host before that
  live action has completed. Source: Phase 9 DS2; FORMAT.md "Failed actions" (`authoring/FORMAT.md:751`).
- **FR-025.** Each live `load_preset` is issued when `stats()` shows the processed sample at or past the action's
  absolute sample. During a take the engine asks for `stats()` every 5 ms, without waiting for an earlier answer, and
  in each take at least 99 % of the times between two questions are 10 ms or less (user ruling 2026-12-25; before it:
  "at least every 10 ms"). Lane C10 reads those times (`records/lane-c10/poll-period.json`).
  - It is `action_failed` at its path if it is issued more than 50 ms after its sample, if it has not completed within
    `settleMs` (default 300 ms) of its sample, or if the host refuses the next piece's upload as `schedule_in_past`
    (DS4 step 7).
  - After an `action_failed`, the engine uploads no further piece and issues no further live action. After the
    `action_failed` of a must-complete live action the actions after it are `not_run` (FR-040), which holds because
    the host accepted none of their items.
  - Its log record carries, in its `live` sub-object (DS12), the issue sample, the issue and completion wall times
    and the lateness.

  Source: Phase 7 DS8; FORMAT.md :661-662, :751.
- **FR-026.** `TakeContent` is built as DS9 states, with `audibleIntervals` from the run configuration's
  `audibleWindowMs` (FR-074). Each marker's `sample` is its effective time, as Phase 7 DS8 defines
  it. Source: Phase 9 FR-004, FR-050.
- **FR-027.** A take ends with `capture.finish`. The attempt is **completed** only when all of these hold:
  - the capture record's `outcome` is `completed`;
  - every action ended `ok`;
  - the promoted files hash equal to the record's `files` hashes.

  Source: plan §18 "audio / video asset validation".
- **FR-028.** The engine uses the host only through `HostAdapter` and `HostPresentationPort`. It never sets a
  parameter through the editor or any other second path. Source: the one-parameter-path rule.
- **FR-029.** `notifications_not_suppressed` and every other capture-record warning is copied into the execution log's
  `warnings`, the run record and the printed run report. Source: Phase 9 FR-025.
- **FR-030.** The engine performs no network call, starts no process (the host and the recorder are started by
  `src/host/` and `src/capture/seams.ts`), and imports no `child_process`. Source: FR-110 of Phase 5;
  `tests/unit/source-scan.test.ts:204`.

### E. Logging

- **FR-031.** Every action in a segment that runs has an `action_started` and an `action_ended` record. Each record has
  a wall time (ISO 8601 UTC with ms), a content-relative sample and an absolute host sample, and the end record has a
  `status`. The statuses are `ok`, `failed` and `not_run`. A `not_run` action has no start record and one end
  record. Source: roadmap :1300 (plan §18 "structured logs for every action; action start / end timestamps"), :1323.
- **FR-032.** Every `set_parameter` (instant or ramp) and every `sweep_parameter` has:
  - `before {value, valueString, source}`, `source` one of `read_stopped` and `derived` (DS5);
  - `after {value, valueString: null, source: 'scheduled', confirmed}`, the transition's resting value (DS5);
  - on the transition that is its parameter's last change in the segment, and only after a completed take,
    `after.readback {value, valueString, source: 'read_after_take'}` from `getParameterDisplay` (DS5).

  The source enum is closed: `read_stopped`, `derived`, `scheduled`, `read_after_take`. Source: roadmap :1301, :1323;
  plan §18 (plan :906).
- **FR-033.** Every MIDI action's events are logged with their type, note, velocity, channel and both samples, in the
  order the host applies them. Source: plan §18 "MIDI event logs".
- **FR-034.** Host lifecycle events are logged in the execution log's `hostEvents[]` with a wall time and the session
  number, and the log names its `hostSessionNumber` and the run record's path. The events are `host.ready`,
  `plugin.edit`, `plugin.restart`, `editor.closed`, `host.error` and `host.exiting`. The host-session record is not in
  the execution log: a session outlives the attempts it serves (DS4 step 1) and its record exists only once it ends,
  after those logs are written and recorded. It is embedded by `$ref` in the run record's `hostSessions[]` (DS10),
  which is rewritten at every state change. Source: plan §18 "host / plugin lifecycle logs" (plan :908).
- **FR-035.** The capture start and stop status is logged: `take_started` carries the `TakeStarted` fields, and
  `take_finished` the capture outcome and category. The capture record is embedded by `$ref`. Source: plan §18;
  Phase 9 A-5.
- **FR-036.** The execution log is written atomically (a temporary file, then rename) and validated against its schema
  before it is written. A log that fails its own schema is an `artifact_write_failed` defect, and it is not recorded.
  Source: Contracts rule.
- **FR-037.** A failure finding has the `RunTimeFinding` form (`src/validator/findings.ts:24-27`): `ruleId`, `severity`
  `error`, `path` (the JSON Pointer of the failed action or entry member), `allowed`, `fixHint` and `message`. The
  printed run report renders the findings in the validation report's text form. Source: roadmap :1309-1310.
- **FR-038.** The deterministic view (DS12) is a function exported by the engine, together with its list of excluded
  members. The list is DS12's closed list and nothing else: wall-clock times, `runId` / `attemptId` / `takeId` /
  `attempt`, `hostSessionNumber`, absolute host samples, every action's `live` sub-object, the `started` and `ended`
  content-relative samples of an action that has one (user ruling 2026-12-24), the embedded capture
  record's run-variable members as DS12 names them, `hostEvents[]` wall times and the host pid, media hashes, and paths
  that contain a `runId` or `attemptId`. Every other member stays compared, in particular `outcome`, `category`,
  `reason`, each check's `name`, `pass`, `category` and `bar`, the capture record's `bars`, `entry.baselineSha256` and
  `runConfigurationSha256`. Source: roadmap :1317; user ruling 2026-12-19; SC-027.
- **FR-074.** **Audible window.** The run configuration's `audibleWindowMs` (DS3) is an integer >= 0, default 250 when
  absent; a negative, fractional or non-integer value is refused by the schema (FR-009). The engine builds each note's
  `audibleIntervals` entry as `[noteOn, min(noteOff, noteOn + audibleWindowMs))`, onset-anchored and clipped to the
  content, and passes an empty `audibleIntervals` when it is 0. The demo-file schema, FORMAT.md and the validator do not
  change. The member is part of the run configuration's hash (`runConfigurationSha256`), so resume (FR-055) re-runs a
  segment recorded under another window. Source: user ruling 2026-12-19; DS9; SC-026.
  - **Amended 2026-12-26** (user ruling, Phase 18 Clarifications Q1, `specs/krate-demo-phase18/spec.md`): 0 still gives an empty `audibleIntervals`, but it now asks for one audible 50 ms window inside the content of each segment with a note, instead of no sound check. A take recorded with 0 before this change was not checked for sound. `--resume` keeps it; record it again.
- **FR-075.** **Pause and continue.** `pause()` during a take ends that take at once as `aborted`: the FR-042 cleanup
  runs, nothing is promoted or recorded for the attempt, and the run waits with its state `paused` and a `paused` event.
  `continue()` re-runs that same segment from its entry state in a new attempt (new attempt id and directory), which
  does not count against `retries`; the run record shows the aborted attempt and the new one. A `pause()` between
  segments waits without ending any take, and `continue()` then starts the next segment. Pause is reached from the CLI
  by the stdin line `pause` and resumed by `continue` (FR-073). Source: user ruling 2026-12-19; DS8; SC-020.
- **FR-076.** **Baseline hash.** Each execution log carries `entry.baselineSha256`: the SHA-256 of the baseline state of
  the session that ran the attempt (the state `resetToKnownState()` restores, FR-019). It is a member of the log's
  schema, is not in DS12's excluded list, and so stays in the deterministic view. A baseline that differs between two
  runs, or between two sessions of one run or of a `--segment` / `--resume` run in a later process, makes the
  deterministic-view comparison fail naming the member `entry.baselineSha256` (SC-001, SC-003, SC-019). The engine does
  not register one session's baseline into another. Source: user ruling 2026-12-19; DS4 step 3; plan §18 "known initial
  plugin state before each segment or run".
- **FR-077.** **`--resume` with `--segment`.** `--resume` combined with one or more `--segment` options is a usage
  error, exit 2, raised before stage 1 with no lock, no host and no write, as `--dry-run` with `--resume` is; the
  engine's `run` refuses a request that carries `mode: 'resume'` together with segment ids in the same way. Source:
  user ruling 2026-12-19; DS11; SC-002, SC-015.

### F. Failures, cleanup and retries

- **FR-039.** Each failure is assigned exactly one DS6 category, with its reason where DS6 gives one. Capture
  categories are carried as `capture_failed(<category>)` (the configuration ones as
  `precondition_failed(<category>)`), host session outcomes as `host_failed(<outcome>)`, editor failures as
  `editor_unavailable(open|close)`, and a changed demo file as `precondition_failed(demo_file_changed)`. Source: plan
  §18 "clear error categories" (plan :911).
- **FR-040.** Every `action_failed` goes through `failureOutcome(compiled, paths)` (failure.ts), which supplies the
  findings. An action is logged `not_run` when the engine did not see it start:
  - a live action that was never issued, except one that failed because it was too late to issue: that one is
    `failed` (FR-025);
  - a scheduled action whose piece the host did not accept, which always holds after a failed must-complete live
    action (FR-024, FR-025);
  - a scheduled action whose piece was uploaded, but whose sample the engine had not seen the loop reach when the
    take ended (an abort, a pause, a capture failure, a host crash or hang, a failed concurrent action).

  `uploads[]` gives each piece's result: accepted, refused or `not_sent`. A piece whose upload the host's end cut
  off, and an empty later piece, stay `not_sent`. A live action's status comes from its issue and its outcome, a
  scheduled one's from the uploaded pieces and the last processed sample the engine saw. Source: Phase 7 DS9;
  FORMAT.md :746-758; the clarification of 2026-12-25.
- **FR-041.** An `entry_state_failed` segment runs no action. All of its actions are `not_run`, it has no recording,
  the later segments still run, and the run ends `failed`. Source: R10.
- **FR-042.** **Cleanup** runs after every failed, aborted or paused take, and at the end of every run. Its steps,
  each with its result in the log (the attempt's execution log; at the end of the run, for a session that is still
  alive, `hostSessions[].cleanup` of the run record, DS10):
  1. `clearSchedule()`, so that no resident item (an earlier action's later note-on, a pending piece) can apply after
     step 2;
  2. `panic()`, which releases every note (Phase 5 FR-054);
  3. `capture.abort(reason)` if a take is active, which stops the recorder and the loop;
  4. `stop()` if the loop still runs;
  5. `presentation.closeEditor()` if the editor is open;
  6. `resetToKnownState()`, verified as in FR-019.

  If any step fails, the session is aborted (`abort(reason)`, outcome `killed`). A segment that follows opens a new
  session. After a `host_failed` the session has already ended: no step is sent to it, and the cleanup consists of
  step 3 (`capture.abort`, which ends the recorder) and recording the session's end. Source: roadmap :1302-1303, :1307;
  plan §18 "cleanup that releases all MIDI notes and stops capture" (plan :913).
- **FR-043.** The **invariant**. After a failed segment's cleanup, one of two things holds:
  - the session is alive with no sounding note, no running loop and a state hash equal to the baseline;
  - or the session is ended.

  No third state is left. Source: roadmap :1307.
- **FR-044.** A `host_failed` ends the attempt, embeds the session record in the run record (DS10), and opens a new
  session: for the retry of the same segment from its entry state while `retries` remain (FR-045), otherwise for the
  next segment. The new session goes through FR-003's bundle check again, but not through stage 2 again: the bundle hash is
  unchanged. Source: Phase 5 FR-090, FR-091.
- **FR-045.** A retriable category (DS7, `host_failed` included) starts a new attempt of the same segment, up to
  `retries` times; after `host_failed` the attempt runs on a new session. When every attempt ends `host_failed`, the
  segment ends `host_failed(<outcome of the last attempt>)`, exit 4. Each attempt
  has its own directory and log; the last attempt's outcome is the segment's outcome. A `retry_scheduled` event names
  the category. Source: plan §18 "retry rules for safe operations".
- **FR-046.** A non-retriable category is never retried, whatever `retries` says. Source: DS7.
- **FR-047.** A configuration category ends the run as `precondition_failed(<category>)`: `recorder_unavailable` from
  the run-level preflight before any host (DS2 step 3, FR-003), and any of the six from `capture.start` at a take,
  after the FR-042 cleanup of that take's session. The segment it is raised in and every later one are `not_run`.
  Exit 6, run record `failed` (DS6), whether or not earlier segments ran. Source: DS6. The categories are
  `recorder_unavailable`, `host_not_realtime`, `size_mismatch`, `window_off_output`, `settle_too_short` and
  `slate_unsupported`.
- **FR-048.** The run ends:
  - `completed` when every segment that was selected completed;
  - `failed` when any segment failed, or when a `validation_failed` at stage 2 or a `precondition_failed` other than
    `lock_held` ended it;
  - `aborted` when it was aborted.

  A stage-1 failure and a `lock_held` refusal write no run record (DS6). Source: roadmap :1320, :1321-1322.
- **FR-071.** **Editor unavailable.** `presentation.openEditor` before a take (DS4 step 6) and
  `presentation.closeEditor` after it or in cleanup (DS4 step 9, FR-042 step 5) are presentation operations whose
  failure is never ignored (add. §11, plan :1798, :1805-1807):
  - a rejection with a `HostAdapterError` is `editor_unavailable(open)` or `editor_unavailable(close)`, a finding at
    `/segments/<i>` carrying the host error's name and message; an `openEditor` request that times out is a hang,
    `host_failed(hung)` (Phase 5 FR-112). A `closeEditor` that times out follows the close rule below (user ruling
    2026-12-19: a failed close after a completed take is a warning), its message and the session's record naming the
    hang;
  - `editor_unavailable(open)` fails the segment before `capture.start`: no take, every action `not_run`, never
    retried (DS7; a plugin whose editor cannot be created does not create it on a repeat). The cleanup runs, and the
    session is then aborted, because the editor's state is unknown; the next segment opens a new session;
  - `editor_unavailable(close)` after a completed take keeps the segment `completed` (its recording is whole) and adds
    a warning; in cleanup it is a failed cleanup step (FR-042). Either way the session is aborted and the next segment
    opens a new one.

  The finding tells the user what to do: retry is pointless, the editor or the session is at fault. Source: add. §11;
  Plan Coverage Matrix row add. §11 (roadmap :2286).
- **FR-072.** **Retry classes are total.** DS7's retried, never-retried and configuration lists and the DS6 map
  (`aborted`; `host_failed` is in the retried class) together equal `FailureCategory` (`src/capture/types.ts:9-14`), with no member in two
  of them. The engine holds the classification as one `Record<FailureCategory, …>`, so a category Phase 9 adds without
  a class fails `npm run typecheck`; SC-012 iterates every member. Source: plan §18 "retry rules for safe operations"
  (plan :912).

### G. Pause and abort

- **FR-049.** The engine exposes `pause()`, `continue()` and `abort(reason)`, and the CLI binds them as DS8 states.
  Source: roadmap :1306.
- **FR-050.** Within 1000 ms of an `abort` or a `pause` reaching the engine:
  - `clearSchedule()` and then `panic()` have been issued (FR-042 steps 1 and 2);
  - no new action, upload or live call has been issued.

  The rest of the cleanup (FR-042 steps 3 to 6) follows for a pause as for an abort, each step logged. Source: roadmap
  :1320.
- **FR-073.** **The CLI binding.** `CliIo` (`src/cli/run.ts:17-22`) gains two seams that `run` uses:
  - `stdinLines`: an async iterable of lines, production `node:readline` over `process.stdin`; the lines `pause`,
    `continue` and `abort` (trimmed, case-sensitive) call the engine's operations, and any other line prints one
    warning line to stderr and is ignored;
  - `signals`: `on(name, handler)` / `off(name, handler)`, production `process.on` / `process.off`; `run` binds
    `SIGINT` and `SIGBREAK` to `abort('signal <name>')` for its lifetime and removes both handlers before it returns.

  Why a seam: on Windows a test cannot deliver SIGINT to a child for its handler to see. Sending SIGINT, SIGTERM or
  SIGKILL there terminates the target unconditionally (Node v24 docs,
  https://nodejs.org/docs/latest-v24.x/api/process.html, "Signal events"). So the handlers are exercised in-process,
  through the seam and through `process.emit` (SC-020). Source: roadmap :1320 ("pause and abort from the CLI"); DS8.
- **FR-051.** Within `quitGraceMs + 2000` ms of an abort, the recorder process has exited and the host loop has
  stopped. Both are logged with wall times. Source: roadmap :1320; Phase 9 `quitGraceMs`
  (`src/capture/configuration.ts:36`).
- **FR-052.** An aborted run:
  - writes its run record with `aborted`;
  - writes no promoted file for the active segment;
  - removes the lock;
  - exits with code 5.

  Source: DS8.

### H. Jobs

- **FR-053.** `run` takes the lock (DS10) after stage 1 and holds it until it exits. While a live lock exists, `run`,
  `validate` and `metadata` each refuse with `precondition_failed(lock_held)`, naming the lock file and the pid, and
  each exits 6; none of them writes anything. The lock is removed on every orderly exit, including failures. Source:
  R28; Phase 4 :1111.
- **FR-054.** The run record and the run event log are written as DS10 states. Each event is one line, validated
  against `urn:krate-demo:run-event:v1`, and appended in order. Source: R28.
- **FR-055.** **Resume** (`--resume`) runs exactly the segments for which one of these holds:
  - `ProjectManager.status()` (Phase 4 FR-101) does not report all three replay kinds `current`;
  - the recorded execution log names a different `runConfigurationSha256` (DS3);
  - the recorded execution log names a different `demoSha256`.

  Every other segment is reported as `kept`. Source: roadmap :1305; R28. Changed by Phase 23 FR-067: the hash of the
  whole demo file is no longer compared, and a missing needed area also runs the segment again.
- **FR-056.** **Crash recovery.** A stale lock (DS10) is recovered as DS10 states before the new run takes the lock. A
  live lock is refused with the lock file's path, the pid and the runId. Source: R28.
- **FR-057.** **Progress events** are delivered to every `onEvent` listener in the same order as the file lines. A
  listener that throws does not stop the run: the error is logged as a warning. Source: R28.
- **FR-070.** **Orphan replay entries are forgotten.** After stage 2 and before the first segment, a full run, a
  `--segment` run and a `--resume` run each call `ProjectManager.forget({kind, key})` (`src/project/index.ts:70`,
  Phase 4 FR-098) for every manifest entry of the replay kinds `execution-log`, `screen-recording` and `plugin-audio`
  whose key is not a segment id of the validated file. The files stay on disk (FR-098 leaves them). Each call is
  listed in the run record's `forgotten[]` and in a run event. A refusal of `forget` is `artifact_write_failed` and
  ends the run before any segment, as `failed`, exit 4. Why: an entry of a removed segment stays stale and blocks its
  dependents (Phase 14's narration track and Phase 15's assembly read the kind as a set) until it is forgotten, and
  Phase 4 hands that call to Phase 10 (FR-098 :779-785, Q2 :1204-1206, edge case :1103). A dry run forgets nothing
  (it writes nothing). Source: Phase 4 FR-098.

### I. Paths and project records

- **FR-058.** The engine passes the capture controller the four DS1 paths of the attempt directory, and creates that
  directory itself. Source: Phase 9 FR-066.
- **FR-059.** Promotion (DS1) renames the attempt's video and WAV over `media/segments/<id>/...`, writes the log, and
  then records the three kinds (DS13). A rename that fails, for example because another program holds the target
  open, is `artifact_write_failed`. The earlier triple stays intact and nothing is recorded. Source: DS1.
- **FR-060.** Every path the engine writes lies inside the project directory. The host's settings directory is Phase
  5's marked temporary directory (Phase 5 FR-148). Source: the real-setup rule.

### J. The command line

- **FR-061.** `RUN_USAGE` becomes
  `Usage: krate-demo run <projectDir> --host <krate_demo_host.exe> [--dry-run] [--segment <id>]... [--resume]`. The
  help line drops "(replay not implemented yet, roadmap Phase 10)". Source: DS11.
- **FR-062.** The exit codes:

  | Code | Meaning |
  |---|---|
  | 0 | completed, or a dry run of a valid file |
  | 1 | validation failed, at stage 1 or stage 2 |
  | 2 | usage error, including a missing, unreadable or invalid `run-configuration.json` (FR-009), `--resume` with `--segment` (FR-077) and `--dry-run` with `--resume` |
  | 4 | run failed (a segment failed, or FR-070's `forget` was refused) |
  | 5 | aborted |
  | 6 | ended by `precondition_failed`, whatever the reason and whenever it was raised: `lock_held` before the lock, `input_not_current` / `plugin_build_changed` / `recorder_unavailable` before any host, and `demo_file_changed` or a configuration category at the take of segment 1 or of any later segment, after other segments have run |

  With several outcomes the first that applies of 5, 6, 1, 4, 0 wins (DS6). `validate` and `metadata` keep their
  codes and add 6, for `lock_held` only (FR-053). Code 3 (not implemented) is retired for `run`. Source: DS6; DS11.
- **FR-063.** The run prints a text report at the end:
  - per segment, the id, outcome, category, attempts and recorded paths;
  - the findings, in validation-report text form;
  - the warnings.

  A plain-text listing shows progress events as they happen, one line per segment-level event. Source: R28.

### K. Reference files

- **FR-064.** `tests/fixtures/demo-files/profundum-reference/` holds a hand-written `demo.json` and a README. The file
  has:
  - at least three segments;
  - instant sets, ramps and a sweep;
  - waits and MIDI (notes and a pattern or chord);
  - an entry preset and entry parameters;
  - one mid-segment `load_preset`, placed in silence as DS14 states: every earlier note's note-off plus the release
    allowance and every earlier transition's end lie before its cursor.

  It stays within DS14's limits, validates against the lane-P6 snapshot copy
  (`tests/fixtures/demo-files/profundum/plugin-metadata.json`), and its README gives every choice a source line and,
  for the `load_preset`, the silent window it sits in (the last earlier sound's end, the preset's cursor, the next
  note's start). Beside it lies the lane's `run-configuration.json`: `capture.videoSize` 960 x 600 (Profundum's editor
  size, as lane C9 used it, `specs/krate-demo-phase9/evidence/lane-c9-takes.json:57`), and the **required** Profundum
  update-state seed, copied member for member from lane C9 (relative path `Krate Audio/Profundum/update_state.json`,
  content `last_check_epoch` 0, session-start key `last_check_epoch`; `lane-c9-takes.json:58-61`), so the editor's
  UpdateChecker finds its cooldown running and never fetches. Without the seed, every take of lane C10 would open Profundum's editor with
  a live update check, an outbound network call the no-network constraint forbids. Source: roadmap :1312-1313.
- **FR-065.** `tests/fixtures/demo-files/fixture-reference/demo.json` uses the fixture plugin's `gain` parameter and
  notes (`fixture_ids.h:27-28`, `fixture_processor.cpp:26`), with its `run-configuration.json` beside it
  (`capture.videoSize` 600 x 400, the fixture's size in lane C9, `specs/krate-demo-phase9/evidence/lanes.md` Lane C9
  "What it runs"). It is the file for the determinism case (SC-019) and the fixture half of SC-003. Both open the
  fixture's real VSTGUI editor on the desktop (`fixture-plugin/src/fixture_controller.cpp:282-284`; every take opens
  the editor, `TakeRequest.host` is "an open session with its editor open", `src/capture/types.ts:34-35`), which the
  repo keeps out of every gate (`tests/host-real/host-window.test.ts:1-4`; lane C9's "Why a lane"), so they run in
  lane C10 and never in an agent's run. Source: the lane rule.
- **FR-066.** Both reference files pass `validateDemo` in the vitest suite. Source: Phase 7 gate.

### L. Hygiene

- **FR-067.** The engine source contains no AI client, no speech or MCP library, no network module, no input-injection
  API and no screen coordinates. The existing lints (`check:no-ai`, `no-input-injection.mjs`, `check:plugin-names`)
  cover `src/engine/`, and `no-input-injection.mjs` ROOTS gain `specs/krate-demo-phase10/evidence`. Source: binding
  constraints.
- **FR-068.** No engine test writes outside a temporary directory (`tests/helpers/temp-dir.ts`). Every test that opens
  a session uses the marked settings directory, and every test plugin is loaded from the build tree by explicit path.
  Source: the real-setup rule.
- **FR-069.** Every contract this phase adds has a `schemaVersion` const and a `$id` ending `:v1`. Every reader checks
  the version before it reads any other member, and refuses another version by name. Source: Contracts rule.

## Success criteria

All SCs are about Windows. "vitest" = `npm test` in `apps/krate-demo` (in `orchestrator-windows`). "contracts" =
`npm run test:contracts`. "typecheck" = `npm run typecheck`. "Lane C10" = a case run only by the lane, never in a
gate and never by an agent.

- **SC-001 (Milestone 2 exit). Lane C10.**
  - **Method:** the Profundum reference file (FR-064) is replayed 5 complete times in one project.
  - **Bars:**
    - all 5 runs exit 0, and every segment's kept take has `outcome: completed` in its execution log and its capture
      record. An earlier attempt that failed and was retried within the run configuration's `retries` does not fail the
      bar; the lane lists every such retry with its category (user ruling 2026-12-24). No capture bar changes: a take
      that fails one is never kept;
    - for each segment and each of the 10 run pairs (a, b) with a the lower-numbered run, the plugin audio over the
      whole content interval nulls to at most −80 dB: 20·log10(rms(a − b) / rms(a)) per channel, aligned at each
      take's `contentStartSample`, the worst channel reported. That is Phase 5's form
      (`apps/krate-demo/tests/host-real/host-profundum.adapter.test.ts:24`). It is computed by `evidence/null.mjs`
      and is not a digest. No window is excluded from the content interval (DS14); `null.mjs` prints each live
      action's silent window from the README;
    - a reference floor: every channel's rms(a) over each segment's content interval is at least −60 dBFS (the
      capture's default `audioFloorDbfs`, `src/capture/configuration.ts:39`). A channel below it fails the lane, and
      `null.mjs` reports it rather than divide by zero or near zero;
    - the deterministic views (DS12) of the 5 execution logs of each segment are deep-equal. The comparison names the
      first differing member path, so a drift of `entry.baselineSha256` (FR-076) between runs or sessions fails this bar
      by that name.
- **SC-002 (modes). vitest, with the fake host and the fake capture tools.**
  1. A dry run spawns no host process (the launcher seam is called 0 times), takes no lock and writes 0 files.
  2. `--segment` runs only the named segment.
  3. The complete file runs every segment in order.
  4. A resume after an injected `action_failed` in segment 2 of 3 runs segment 2 only and reports 1 and 3 `kept`.
  5. An unknown `--segment` id exits 2 before any host starts.
  6. `--resume` together with `--segment` exits 2 before stage 1 (0 host spawns, no lock, 0 files written), and the
     engine's `run` refuses `mode: 'resume'` with segment ids (FR-077); `--dry-run` with `--resume` still exits 2.
- **SC-003 (re-run equals full run). Lane C10.** Segment 2 run alone (`--segment`) nulls against segment 2 of a
  complete run at ≤ −80 dB over the content interval, with SC-001's null form and reference floor:
  - with the real host and the fixture plugin (FR-065);
  - with one Profundum segment.

  Both also require the deterministic view (DS12) of the re-run's execution log to equal that of segment 2 in the
  complete run, `entry.baselineSha256` included, naming the first differing member otherwise (FR-076). Both open a real editor window on the desktop, so neither is an agent-run case (FR-065).
- **SC-004 (failure injection). vitest.** One case per roadmap category (roadmap :1321-1322), plus the editor; each
  asserts its own bars:
  - **Capture failure** (`recorder_exited` on both attempts, `retries: 1`) → retried once, then
    `capture_failed(recorder_exited)`. The fake host received `clearSchedule` then `panic`, both before `stop`; it
    holds 0 sounding notes after cleanup; the capture controller has no active take; the state hash equals the
    baseline; the run record's `state` is `failed`, exit 4.
  - **Action timeout** (a `load_preset` completing after `settleMs`) → `action_failed` at its path, with the same bars
    as the capture case.
  - **Host crash** (the fake host exits mid-take, `retries: 0`) → `host_failed(crashed)`. The session outcome is
    `crashed`; the capture take was aborted and the fake recorder process has exited; no further request reaches the
    crashed session; the next segment opens a new session (launcher seam called twice); the run record embeds the
    crashed session's record; `state` `failed`, exit 4. The retry of a crash is SC-028.
  - **Failed precondition** (the bundle hash differs) → `precondition_failed(plugin_build_changed)`: 0 host spawns,
    0 recorder starts and 0 preflight calls; the run record's `state` is `failed` (the lock was taken, DS6); exit 6;
    the lock is removed.
  - **Editor unavailable** (the fake host rejects `editor.open` with `editor_unavailable`) →
    `editor_unavailable(open)` at `/segments/<i>`: 0 `capture.start` calls for that segment, its actions `not_run`,
    1 attempt with `retries: 3`, the session aborted and the next segment on a new session; `state` `failed`, exit 4.
    A second case rejects `editor.close` after a completed take: the segment stays `completed`, a warning names
    `editor_unavailable(close)`, and the next segment opens a new session.
- **SC-005 (log completeness). vitest.** For the Profundum fixture with the fake host:
  - every action path has exactly one start and one end record, or one `not_run` end record;
  - every `set_parameter` and `sweep_parameter` has `before` with `source` `read_stopped` or `derived`, and `after`
    with `source: 'scheduled'`, `value` equal to its `ResolvedTransition.restsAt`, and `confirmed: true` exactly when
    the fake host's `schedule.applied` listed its index;
  - a parameter with two transitions in one segment gets two different after values, each equal to its own
    transition's resting value; only the later one carries `readback`, with `source: 'read_after_take'` and the
    fake host's `param.get` value and display string after the take; a transition followed by a clearing action of
    its parameter carries no `readback`;
  - every MIDI event has both samples;
  - the log names its `hostSessionNumber` and holds no host-session record; the run record's `hostSessions[]` holds
    the ended session's record (FR-034).
- **SC-006 (the gate). vitest.**
  - An invalid file: 0 host spawns, 0 recorder starts, 0 files written, exit 1.
  - A file changed between stage 1 and the first take (the fs seam swaps the bytes): no take starts and the run ends
    `precondition_failed(demo_file_changed)`, exit 6, every segment `not_run`.
  - A file changed between segment 1 and segment 2: segment 1 stays completed and recorded, segment 2 does not
    start, the run ends `precondition_failed(demo_file_changed)`, exit 6.
  - **Edited after `validate`, invalid:** `validate` passes and records its report; `demo.json` is then edited into a
    file that fails validation; `run` exits 1 at stage 1 with 0 host spawns (fake launcher), and the stage-1 report it
    returns and prints has `demoFile.sha256` (`src/validator/report.ts:23`) equal to the new bytes' hash, not the
    recorded report's.
  - **Edited after `validate`, still valid:** `run` re-records `demo-file` and a `validation-report` whose
    `demoFile.sha256` equals the new bytes' hash before the first replay kind is recorded and before the first
    `capture.start` (the manifest's record order and the fake capture's call order are both asserted).
- **SC-007 (contracts). node --test** `contracts/execution/*.test.mjs`:
  - valid fixtures pass and invalid ones fail (one invalid fixture per required member, plus a wrong `schemaVersion`)
    for execution-log, run-record, run-lock, run-event and run-configuration;
  - an execution-log fixture embedding a Phase 9 valid capture record by `$ref` passes;
  - one embedding an invalid record fails;
  - the execution log has no `hostSession` member (a fixture with one fails) and requires `hostSessionNumber`;
  - a run-record fixture whose `hostSessions[]` embeds a valid Phase 5 host-session record by `$ref` passes, and one
    embedding an invalid record fails;
  - a run-record fixture with `category: precondition_failed`, `reason: demo_file_changed` passes, and one with a
    reason outside DS6's closed list fails.
- **SC-008 (stage-2 refusal). vitest.** A fake plugin whose buses make the file invalid at stage 2 ends `validation_failed`,
  exit 1, with `shutdown` called, 0 `process.start`, 0 `editor.open`, and no capture call but FR-003's preflight (DS2 step 3).
- **SC-009 (run-time ramp starts). vitest.** For each of `the_mass` (entry preset), `bass_morph` (same-cursor
  non-automatable set) and `glide_line` (`load_preset`), the uploaded schedule's first item of each run-time ramp has
  the value the fake host returned for `param.get` at the clearing point. No `param.get` is made during the take. The
  upload count during the take is 1 plus the segment's live actions (1 for `the_mass` and `bass_morph`, 2 for
  `glide_line`); the second `glide_line` upload reaches the fake host after its `preset.load` completed; and the
  absolute samples of all uploaded items equal, item for item, those of the same segment compiled into one upload.
- **SC-010 (failed-segment invariant). vitest.** After each SC-004 case and after an `entry_state_failed`, the fake
  host is in one of two states, with no third state:
  - alive with `stateHash == baselineHash`, 0 sounding notes and the loop stopped;
  - ended (`crashed` for the host-crash case, `killed` where the cleanup aborted the session).

  The failed-precondition case has no host to check: its bar is 0 host spawns (SC-004).
- **SC-011 (lock and crash recovery).**
  - **vitest:**
    - a live lock (the pid of the test process) makes each of `run`, `validate` and `metadata` exit 6, print
      `lock_held` with the lock path and the pid, and write nothing (one case per command);
    - a lock naming a dead pid is recovered and the old run record becomes `interrupted`.
  - **Lane C10:** a hard kill (`taskkill /F /PID`) of the Node driver mid-take leaves no `krate_demo_host.exe` and no
    `ffmpeg.exe` from that run within 5 s, and a following `--resume` completes.
- **SC-012 (retries). vitest.**
  - `frames_dropped` once with `retries: 1` → completed on attempt 2, with two attempt directories.
  - `recorder_killed` once with `retries: 1` → completed on attempt 2.
  - `audio_invalid` with `retries: 3` → 1 attempt only; `output_unreadable` with `retries: 3` → 1 attempt only.
  - `action_failed` → 1 attempt only.
  - `host_failed` is retried like the capture categories (SC-028).
  - **Every category classified:** a case iterates every member of `FailureCategory` (the 26 names of
    `src/capture/types.ts:9-14`, listed in the test) and asserts its class (retried, never retried, configuration,
    DS6 map) equals DS7's (13 retried including `host_failed`, 6 never retried, 6 configuration, `aborted` mapped),
    that the four classes are disjoint and that their union is the whole list (FR-072). The
    classification's `Record<FailureCategory, …>` type makes `npm run typecheck` fail on an unclassified member.
- **SC-013 (paths and records). vitest.** After a completed fake run:
  - the manifest holds `demo-file`, `validation-report` and, per segment, the three replay kinds at
    `expectedPath(kind, id)`;
  - each attempt directory holds `capture-record.json` and `capture-log.jsonl`;
  - after a failed attempt, the earlier triple's hashes are unchanged.
- **SC-014 (hygiene). vitest + scripts in `orchestrator-windows`.**
  - `check:no-ai`, `check:plugin-names` and `no-input-injection.mjs` pass with the new ROOTS;
  - `tests/unit/source-scan.test.ts` finds `child_process` only in `src/host/` and `src/capture/seams.ts`;
  - no engine file imports `node:net`, `node:http`, `node:https` or `node:dgram`.
- **SC-015 (CLI). vitest.**
  - The usage and help lines are pinned.
  - Each FR-062 exit code is reached, including:
    - 2 for `--resume` combined with `--segment` (FR-077; no lock, 0 host spawns, 0 files written), and for
      `--dry-run` combined with `--resume`;
    - 2 for a project with no `run-configuration.json` (the message names the file; no lock, 0 host spawns), and 2
      for an invalid one (the message names the JSON Pointer);
    - 6 for a `precondition_failed` raised after segment 1 completed: one case with `demo_file_changed` before
      segment 2, one with the fake capture's `capture.start` raising `window_off_output` at segment 2. Segment 1 stays
      recorded; segment 2 and later are `not_run`;
    - `validate` with no `run-configuration.json` still exits 0 on a valid file (the fallback, DS3).
  - `run-gate-cli.test.ts` no longer expects exit 3 (:73).
  - The stage-1 path of an invalid file still imports no host module (the narrowed :117).
- **SC-016 (real setup untouched). Lane C10.**
  - `specs/krate-demo-phase3/evidence/system-listing.mjs --out` is taken before and after the lane, and `--compare`
    prints `identical`. It lists `launch-env.mjs`'s `protectedRoots`, which include the system VST3 folders,
    `%CommonProgramFiles(x86)%\VST3` and `Documents\Krate Audio` (`system-listing.mjs:4-5`), as lane C9 did.
  - Every host-session record of the lane's runs (the run records' `hostSessions[]`) has, for each seed,
    `sha256Before` equal to `sha256After` (`contracts/host-session/host-session.schema.json`, `seeds`), and every
    session directory lies under `os.tmpdir()` with its marker present. The host-session records of the lane's two
    `metadata` commands are held to the same seed checks.
  - Every Profundum session of the lane was seeded with the update-state seed (FR-064); the lane refuses, exit 2 and
    nothing launched, when the reference project's `run-configuration.json` lacks it.
  - Every written path lies under the lane's temporary project directory or the marked session directories. The
    `metadata` commands run with `TEMP` and `TMP` inside the lane's directory, so their work directories lie there too.
- **SC-017 (CI). PENDING-CI, `orchestrator-windows`.** typecheck, lint, test and test:contracts are green on the
  roadmap PR. `native-windows` needs no change (no C++).
- **SC-018 (progress and report). vitest.**
  - The event sequence for a 2-segment fake run equals a pinned list of event types.
  - Every line of `run-events.jsonl` validates.
  - The printed report is pinned as text.
- **SC-019 (determinism, fixture). Lane C10.** The fixture reference file (FR-065) is replayed 3 complete times with
  `krate-demo run`, the real host, the fixture plugin and the real capture controller. It opens the fixture's editor on
  the desktop, so it is a lane case (FR-065). The bars:
  - every run exits 0 and every segment's kept take is `completed`, retries listed, as in SC-001 (user ruling
    2026-12-24);
  - content audio nulls ≤ −80 dB pairwise with SC-001's form and reference floor;
  - the deterministic views are equal, `entry.baselineSha256` included; a differing member is reported by its path
    (FR-076).
- **SC-020 (pause and abort).**
  - **vitest, engine API, fake clock:**
    - `abort` mid-take → within 1000 ms `clearSchedule` then `panic`, no later action, upload or live call; the
      recorder ended and the loop stopped within `quitGraceMs + 2000` ms; every FR-042 step logged with its result;
      0 sounding notes; the run record `aborted`; exit 5; the lock removed;
    - `pause` mid-take → within 1000 ms `clearSchedule` then `panic`, no later action; every FR-042 step logged with
      its result; 0 sounding notes; the take `aborted` and nothing promoted or recorded; the run record `paused` with
      a `paused` event and no further take starting while paused; then `continue` → the same segment re-runs from its
      entry state in a new attempt that completes (a `continued` event), and the retry count used stays 0 (with
      `retries: 0` the segment still completes);
    - `pause` between two segments → no take is ended, the next segment does not start until `continue`.
  - **vitest, CLI (FR-073):** `run` is driven in-process through `CliIo` with the fake host and the fake capture:
    - the stdin lines `pause`, then `continue`, then `abort` meet the same bars as the engine cases above, and the run
      exits 5;
    - the signal seam's `SIGINT` and, in a second case, `SIGBREAK` each abort with the same bars and exit 5;
    - with the production signal binding, `run` adds exactly one listener each for `SIGINT` and `SIGBREAK` while it
      runs (`process.listenerCount`) and removes them before it returns, and `process.emit('SIGINT')` during the run
      reaches its abort.
  - **Lane C10, real timings, through the CLI:** the lane writes `pause`, `continue` and `abort` to the run's stdin
    (FR-073). Bars: from each line's write, `panic` within 1000 ms in the host's protocol log; after `abort`, the
    recorder exited and the loop stopped within `quitGraceMs + 2000` ms; 0 sounding notes after each cleanup (the
    host-session record's `lastPanicReleased` and the stop summary); exit 5.
- **SC-021 (notification warning). vitest.** A capture record carrying `notifications_not_suppressed` puts the warning
  in the execution log, the run record and the printed report.
- **SC-022 (tailSamples). vitest.** `pluginInfo().tailSamples` equals the fake host's `plugin.load` value, and stage 2
  passes it in `pluginFacts`.
- **SC-023 (hash-bound replay, R11). typecheck + vitest.** Phase 7's hand-off R11 (`specs/krate-demo-phase7/plan.md:1298`):
  - a type-level test in `tests/unit/engine-api-types.test.ts`, compiled by `npm run typecheck` (as
    `tests/unit/host-api-types.test.ts` is): `expectTypeOf` shows that the parameters of `run`, `pause`, `continue` and
    `abort` contain neither `CompiledDemo` nor `ValidatedDemo` at any depth, and `// @ts-expect-error` lines show that
    passing a `CompiledDemo` or a `ValidatedDemo` in `run`'s request does not compile;
  - a runtime case with the `validate` and `compile` seams (FR-012) wrapping the real functions: `compile` is called
    exactly once per run, with the very object (`toBe`) that the stage-2 `validateDemo` call returned, never with the
    stage-1 result; a dry run calls it once with the stage-1 result and starts no host.
- **SC-024 (orphan replay entries, Phase 4 FR-098). vitest.** A project recorded by a fake run of three segments
  `s1`, `s2`, `s3`; `s2` is removed from `demo.json`; `run` (full) and, in a second case, `run --resume` then:
  - call `forget` for `execution-log:s2`, `screen-recording:s2` and `plugin-audio:s2`, listed in the run record's
    `forgotten[]`;
  - `status` lists no `:s2` entry, and no dependent is blocked by one;
  - the three `s2` files are still on disk;
  - a dry run forgets nothing.
- **SC-025 (failed live action leaves later actions unrun). vitest.** A segment with a `load_preset` followed, exactly
  `settleMs` later, by a fixed-time `set_parameter` and a `play_note`:
  - the fake host's `preset.load` completes after `settleMs` → `action_failed` at the `load_preset`'s path; the fake
    host received no upload holding any item of the two later actions and applied none of them; both are logged
    `not_run`; the cleanup's first two calls are `clearSchedule` then `panic`;
  - the fake host's `preset.load` completes inside `settleMs`, but the next piece's upload is refused with
    `schedule_in_past` → `action_failed` at the `load_preset`'s path, with the same bars;
  - the fake host's `preset.load` completes in time → the second piece is uploaded, both later actions are `ok`, and
    their applied samples equal those of a single upload.
- **SC-026 (audible window). vitest.** A segment with three notes (one 100 ms, one 1000 ms, one at the content's end):
  - with the default configuration, the `TakeContent` handed to the fake capture has `audibleIntervals`
    `[noteOn, min(noteOff, noteOn + 250 ms))` for each note, clipped to the content;
  - with `audibleWindowMs: 600` the intervals use 600 ms; with `audibleWindowMs: 0` the list is empty;
  - `audibleWindowMs` of -1, 1.5 or `"250"` is refused by the run configuration's schema as a usage error, exit 2,
    naming the JSON Pointer `/audibleWindowMs`;
  - the demo file, its schema and `authoring/FORMAT.md` are byte-identical before and after (no schema change);
  - `runConfigurationSha256` differs between a 250 and a 0 configuration, and `--resume` re-runs the segment recorded
    under the other value (FR-055).
  - **Amended 2026-12-26** (user ruling, Phase 18 Clarifications Q1, `specs/krate-demo-phase18/spec.md`): with `audibleWindowMs: 0` the list stays empty, and 0 now asks for one audible 50 ms window inside the content of each segment with a note (Phase 18 SC-012a tests it).
- **SC-027 (deterministic view). vitest.** On a fixture execution log pair:
  - the view of a log is the log without exactly the members of FR-038's list, and `deterministicViewExclusions()`
    returns that list, which the test pins;
  - two logs differing only in those members have deep-equal views;
  - two logs differing in `outcome`, in one capture-record check's `name`, `pass` or `bar`, in the capture record's
    `bars`, in `entry.baselineSha256` or in `runConfigurationSha256` have different views, and the comparison reports
    the differing member's JSON Pointer (FR-076).
- **SC-028 (host failure retries). vitest.**
  - The fake host exits mid-take once with `retries: 1` → attempt 1 `host_failed(crashed)`, attempt 2 runs on a new
    session (launcher seam called twice) from the entry state and completes; two attempt directories; the crashed
    session's record is embedded in the run record; the retry counts against `retries`.
  - The fake host exits mid-take on every attempt with `retries: 1` → exactly 2 attempts, the segment ends
    `host_failed(crashed)`, exit 4, the later segments still run on a further new session.
  - `hung` and `killed` outcomes are retried the same way, and `retries: 0` gives 1 attempt.

## Lanes that need the user or the main loop

Each lane has a script under `specs/krate-demo-phase10/evidence/` and an entry in `evidence/lanes.md`. No agent runs
any of them.

| Lane | Who | What | Why it needs the user |
|---|---|---|---|
| B10 | main loop | Build `krate_demo_host`, its tests, the fixture plugin and Profundum in the phase tree with system installs OFF | Building a plugin bundle target installs into the system VST3 folder, and a plugin loaded in the user's host locks it |
| C10 | main loop, on the user's prepared desktop, unattended (as lane C9) | Preconditions, each a refusal with exit 2 and nothing launched: lane B10 passed for HEAD; FFmpeg found; the desktop unlocked; the reference project's `run-configuration.json` holds the Profundum update-state seed (FR-064). Then: the system listing before (`system-listing.mjs --out`); `init` → `metadata` → `validate` → five `run`s of the Profundum reference file in a project under `F:/tmp/krate-demo-phase10/`; three `run`s of the fixture reference file in its own project (SC-019); a `--segment` re-run in each project (SC-003); pause, continue and abort written to a run's stdin (SC-020); a hard kill and `--resume` (SC-011); the system listing after and `--compare`, the seed and marker checks (SC-016). Gives SC-001, SC-003, SC-011, SC-016, SC-019 and SC-020 | Real editor windows on the interactive desktop and a real-window recording, which no gate may do (as lane C9, `specs/krate-demo-phase9/evidence/lanes.md` Lane C9 "Why a lane") |
| CI | user | `orchestrator-windows` on the roadmap PR (SC-017) | Every CI trigger |

Records: lane B10 writes `evidence/records/lane-b10/`; lane C10 writes `evidence/records/lane-c10/`: per run its run
record, run events and per-segment execution logs and capture records; `null.json` (every pair's null per channel and
segment, the reference floors and the live actions' silent windows); `deterministic-views.json` (the excluded-member
list and the comparison); `pause-abort.json` (each stdin line's write time and the protocol-log times of `panic`,
recorder exit and loop stop); `hard-kill.json`; `sessions.json` (seed hashes and markers); `listing-before.json`,
`listing-after.json` (kept local, as lane C9's); `result.json` (pass / fail per SC). No media file enters the repo.
`evidence/lanes.md` gives each lane's preconditions, commands, record and status, in lane C9's form.

Not needed in this phase: pluginval, `tools/gen-screenshots.js`, voice files, an authoring trial and a CPU lane. No C++
changes, so no clang-tidy target change.

## Contracts

| Name | Version | Writer | Reader | Version checked where |
|---|---|---|---|---|
| `urn:krate-demo:execution-log:v1` | `schemaVersion: 1` | engine (FR-036) | the engine's resume (FR-055); Phase 15 later | `readExecutionLog` before any member is read |
| `urn:krate-demo:run-record:v1` | 1 | engine (DS10) | crash recovery (FR-056); the CLI report | `readRunRecord` |
| `urn:krate-demo:run-lock:v1` | 1 | `run` (FR-053) | `run`, `validate`, `metadata` | `readRunLock` |
| `urn:krate-demo:run-event:v1` | 1 | engine (FR-054) | tests; any listener | the contract test; `parseRunEvent` |
| `urn:krate-demo:run-configuration:v1` | 1 | the user (hand-written) | `run`, `validate` (FR-009) | `readRunConfiguration` |
| `urn:krate-demo:capture-record:v1` | 1 (Phase 9) | capture controller | embedded by `$ref` in the execution log | Phase 9's reader; Ajv resolves the `$ref` (Ajv 8.20.0, `package.json`) |
| `urn:krate-demo:host-session:v1` | 1 (Phase 5) | adapter | embedded by `$ref` in the run record's `hostSessions[]` (FR-034) | Phase 5's reader |
| validation report | its current version (Phase 7) | `validate`, `run` | the project's FR-100 gate | unchanged |

The schemas live in `apps/krate-demo/contracts/execution/`. The execution log holds:
- `runId`, `attemptId`, `attempt`, the segment's `{id, index, path}`;
- `demoSha256`, `snapshotSha256` and `validationReportSha256`;
- `pluginBuild`, `host {version, exeSha256}`, `runConfiguration` and its `runConfigurationSha256`;
- `outcome`, `category` and `reason` (DS6 form) and the wall times;
- `entry {resetVerified, baselineSha256, presetId?, parameters, state}` (FR-076);
- `runTimeStarts[]`;
- `uploads[]`: per schedule piece (DS4 step 5), its index, the action paths it carries and the host's `UploadSummary`
  or refusal;
- `actions[]`, each with `{path, type, timingClass, cursorMs, sample, absoluteSample, status, started, ended, before?,
  after?, midi?, live?}`, `before` and `after` as FR-032 states and `live` as FR-025 states;
- `hostSessionNumber`, `runRecordPath` and `hostEvents[]` (FR-034). There is no `hostSession` member: the host-session
  record lands in the run record's `hostSessions[]`;
- `capture`, by `$ref`;
- `captureRecordPath` and `captureLogPath`;
- `artifacts[] {kind, path, sha256}`;
- `findings[]`, `warnings[]`;
- `cleanup {scheduleCleared, notesReleased, captureStopped, processStopped, editorClosed, stateReset,
  presentationReset: 'not_applicable'}`, each with its result.

The run record holds the members DS10 lists, among them `hostSessions[]` (each embedding a host-session record by
`$ref` once the session has ended) and `forgotten[]`, and each segment's `category` and `reason` in the DS6 form, the
`precondition_failed` reasons included (`demo_file_changed` among them).

## Safety

- **Real setup.** Plugins load from the build tree by explicit path, through the project's `pluginModule`. Host
  settings live in Phase 5's marked temporary session directory (FR-148), and seeds are written there only. Tests
  write only to `tests/helpers/temp-dir.ts` directories, and the lane writes to its temporary project. Nothing writes
  to a system plug-in folder, ProgramData or the user's settings (SC-016).
- **No AI and no network.** The engine has no model call, no speech service, no MCP server and no network call. The
  recorder's local control connection is Phase 9's and stays inside `src/capture/`.
- **No input injection.** The engine sends only the host's semantic messages. No member holds a screen position.
- **Hash-bound replay.** Only a `ValidatedDemo` from stage 2 reaches `compile`. FR-006 guards the bytes until the last
  take.
- **Audio.** The cleanup clears the schedule and then releases notes with `panic`, both before `stop` (Phase 5
  FR-106, FR-111). A host whose cleanup
  fails is killed. No audio goes to a device: the plugin's sound is the host's WAV (Phase 9 D4).
- **Processes.** The host and the recorder die with the Node process through libuv's job object (Phase 9 FR-015). The
  engine starts no process itself.
- **Threads.** No native change. The engine runs on Node's main thread and never touches the host's audio thread
  except through the protocol.

## Edge cases

| Case | Outcome |
|---|---|
| Invalid file | Stage 1 refuses: nothing starts, exit 1 |
| File edited after `validate`, before `run` | Stage 1 validates the new bytes (the run never trusts an old report); SC-006 |
| File edited mid-run | FR-006: `precondition_failed(demo_file_changed)`, exit 6; that segment and later ones `not_run` |
| Segment removed from `demo.json` after a recorded run | FR-070: its replay entries are forgotten, the files stay; SC-024 |
| `run-configuration.json` missing or invalid | `run`: usage error, exit 2, naming the file (FR-009); `validate`: fallback or exit 1 (DS3) |
| Editor cannot be opened | `editor_unavailable(open)`, not retried, session ended (FR-071) |
| A live `load_preset` fails | `action_failed`; the later actions were never uploaded and are `not_run` (FR-024, FR-025; SC-025) |
| Unknown parameter or preset ID in the file | Refused by the validator at stage 1 (Phase 7) |
| Preset present in the snapshot but refused at run time (`preset_refused`) | Entry preset → `entry_state_failed`; live → `action_failed` |
| Ramp on a non-automatable parameter | Refused by the validator; the adapter also refuses it (Phase 5 FR-104) |
| Plugin crash or hang | `host_failed(crashed\|hung)`, cleanup, retried on a new session from the entry state up to `retries` (FR-045; SC-028), then the next segment on a new session |
| `--resume` with `--segment` | Usage error, exit 2, nothing starts (FR-077) |
| Pause mid-take | Take ended `aborted`, cleanup, wait; `continue` re-runs the segment in a new attempt, no retry used (FR-075) |
| Baseline differs between runs or sessions | The deterministic view differs at `entry.baselineSha256`; SC-001 / SC-003 / SC-019 fail by that name (FR-076) |
| Slow-attack or drone patch | `audibleWindowMs` 0 or longer in `run-configuration.json` (FR-074) |
| Notes left on after an abort | `panic` in the cleanup; SC-004 and SC-020 count 0 sounding notes |
| Editor closed by someone mid-take | `capture_failed(window_closed)`, not retried |
| Recorder (FFmpeg) missing | `precondition_failed(recorder_unavailable)` from the run-level preflight (DS2 step 3), before any host, exit 6 |
| Another configuration category at a take (`window_off_output`, `size_mismatch`, ...) | Raised by `capture.start` with the session up; FR-042 cleanup, then `precondition_failed(<category>)`, exit 6 (FR-047) |
| Missing voice file | Not reached: voice is Phase 14 |
| Contract version mismatch (run-configuration, lock, record, log) | Refused by name, with the version found |
| Plugin bundle rebuilt since `metadata` | `precondition_failed(plugin_build_changed)` |
| Stale lock whose pid has been reused | Treated as live; the refusal names the lock file to delete |
| Target media file held open by a player | `artifact_write_failed`; the earlier triple is intact |
| Presentation or `select_page` actions in the file | Refused at stage 1 until Phase 12 |
| Notifications not suppressed | A warning in the log, the run record and the report |
| A note silent for its first `audibleWindowMs` (default 250 ms; 0 disables the check) | `capture_failed(audio_invalid)`, not retried (DS9, FR-074) |
| Disk full while writing the log | `artifact_write_failed`; nothing recorded |

## New components

| Component | Location |
|---|---|
| Engine run loop, modes, segment sequence, cleanup, retries | `apps/krate-demo/src/engine/run.ts`, `segment.ts`, `cleanup.ts` |
| Run-time start resolution (R2) | `apps/krate-demo/src/engine/start-values.ts` |
| Execution log builder, writer and deterministic view | `apps/krate-demo/src/engine/execution-log.ts` |
| Lock, run record, run events, recovery | `apps/krate-demo/src/engine/jobs.ts` |
| Run configuration reader | `apps/krate-demo/src/engine/run-configuration.ts` |
| Contracts and tests | `apps/krate-demo/contracts/execution/*.schema.json`, `fixtures/`, `execution-contract.test.mjs` |
| CLI `run` | `apps/krate-demo/src/cli/run-command.ts` (replacing the exit-3 path of `run-gate.ts`) |
| Reference files | `apps/krate-demo/tests/fixtures/demo-files/profundum-reference/`, `.../fixture-reference/` |
| vitest cases | `apps/krate-demo/tests/unit/engine-*.test.ts`, the type-level `tests/unit/engine-api-types.test.ts` (SC-023) |
| Lane scripts | `specs/krate-demo-phase10/evidence/lane-c10.mjs` (drives `krate-demo run` for SC-001, SC-003, SC-011, SC-016, SC-019, SC-020), `null.mjs`, `lanes.md`, `records/` |

## Review notes

- **The roadmap names one `execution/execution-log.json`. This spec keeps Phase 4's per-segment logs (DS1).** The
  grill should confirm this reading.
- **DS4 step 5 resolves run-time starts off camera.** The alternative is to read values during the take and upload
  span by span. It is rejected because a same-cursor ramp (`bass_morph`) leaves zero time for the read.
- **DS8 uses stdin line commands for pause and abort.** The alternative is a control file the engine polls. RULED
  2026-12-19: stdin lines (FR-073, FR-075).
- **DS9's 250 ms note window is a generic rule.** The alternative is an empty `audibleIntervals`, which gives a weaker
  "valid recording" in SC-001.
- **DS9 fails a legitimate slow-attack demo.** For the grill. A note whose patch has a slow attack (an envelope
  attack set in the file, or a drone instrument such as Vorago) can stay under −60 dBFS for its first 250 ms. Every
  take then fails `audio_invalid`, which is never retried, and neither the file nor the validator can express or
  catch it. That works against "nothing plugin-specific; a second plugin onboarded through metadata" (roadmap Core
  Philosophy :184-186; Milestone 6). Candidate rules, every one kept in data rather than plugin code:
  (a) take each note's interval from the end of the note instead of its onset (`[max(noteOn, noteOff − 250 ms),
  noteOff)`), so a slow attack has reached level; (b) make the window a run-configuration value (`audibleWindowMs`,
  0 = no audible intervals) per project; (c) a per-segment or per-note opt-out in the demo file, which changes the
  demo-file schema and FORMAT.md together; (d) report an `audio_invalid` caused only by a note-onset interval as a
  warning, not a failure. RULED 2026-12-19: (b), see Clarifications and FR-074; Profundum's reference file is not
  affected (its notes speak at once).
- **DS12's exclusion list is a reading of "apart from timestamps".** For the grill. The roadmap's bar is "the logs
  are equal apart from timestamps" (roadmap :1317). DS12 also excludes the ids (`runId`, `attemptId`, `takeId`), the
  attempt and session numbers, absolute host samples, each live action's `live` sub-object (issue sample and
  lateness, which a poll-issued RPC cannot hold constant), media hashes, run paths, the pid, and the run-variable
  members of the embedded capture record (its measurements, files, tools and recorder). Each is a time, a place or a
  name that differs by construction, not a behaviour. The capture record's deterministic members (`outcome`,
  `category`, `configuration`, `bars`, and each check's name, verdict, category and bar) stay in the compared view,
  so the check list and its bars must match run for run. RULED 2026-12-19: this reading stands (FR-038, SC-027).
- **The piecewise schedule (DS4 step 5) tightens a live action's deadline slightly.** A `load_preset` that completes
  inside `settleMs` but so late that its next piece cannot be placed at least one block ahead of the loop now fails
  (`schedule_in_past`). The alternative, one upload and a log of which later items the host applied after the
  failure, would let later actions run, which FORMAT.md's rule (`authoring/FORMAT.md:751`) forbids. RULED 2026-12-19:
  the pieces stand (FR-024, FR-025, SC-025).
- **`editor_unavailable(close)` after a completed take is a warning, not a failure (FR-071).** The recording is
  whole and verified; the session is ended so that the next segment starts clean. The alternative, failing the
  segment, would discard a valid recording for a fault that comes after it. RULED 2026-12-19: a warning (FR-071).
- **`output_unreadable` is never retried; `recorder_killed` is retried (DS7).** Noted for the grill, with the reasons
  DS7 gives.
- **Bar-anchored content starts** (the transport at the same position for every take) were considered for DS14 and
  rejected: the null is taken over the content interval only. SUPERSEDED 2026-12-24: lane C10's nulls failed (-4 to
  -56 dB) because the start sample differed per take; the user ruled a start on a whole second (DS14, Phase 9 A-12).
- **Review round 1 (2026-12-19), roadmap citations.** Re-reading roadmap Phase 10 showed several component citations
  about five lines early (the engine is :1297-1299, the plan §18 list :1300-1303, the modes :1304-1306, the
  invariant :1307, entry states :1308, failed actions :1309-1310, jobs :1311); they were corrected in place.
- **Review round 1 (2026-12-19), `run-configuration.json` exit codes.** A missing or invalid file is exit 2 for `run`
  (a required run input, like a missing `--host`) and exit 1 for `validate` (its existing input-failure path, which
  every other unreadable input of `validate` already takes). Noted for the grill.
- **Review round 1 (2026-12-19), issue on SC-019 and SC-003's opt-in half.** Option (a) was taken: both moved into
  lane C10 (FR-065, Lanes). Option (b), an engine seam that skips `openEditor` for a WAV-only capture, was not taken:
  it adds a code path that production never uses, only to make a test agent-runnable.

## Clarifications

### Session 2026-12-19 (user rulings, grill after the clarification scan)

- Q: How are a note's audible intervals derived without plugin knowledge (DS9)? → A: a run-configuration member
  `audibleWindowMs` (default 250, 0 = no audible intervals), onset-anchored; per-project data, no demo-file schema or
  FORMAT.md change. [FR-026, FR-074, SC-026]
- Q: What does a human `pause` do, and over which channel (DS8)? → A: stdin lines; `pause` ends the current take at
  once as `aborted`, runs the cleanup and waits; `continue` re-runs the segment in a new attempt that is not a retry.
  [FR-049, FR-050, FR-073, FR-075, SC-020]
- Q: What is the known initial state a segment resets to when a run opens several sessions or `--segment` / `--resume`
  run in a later process (DS4 step 3)? → A: each session's own baseline, its SHA-256 recorded in every execution log
  (`entry.baselineSha256`) and kept in the deterministic view, so drift between runs or sessions fails SC-001 / SC-003
  / SC-019 by member name. [FR-019, FR-076, SC-001, SC-003, SC-019]
- Q: Which members may the deterministic view leave out (DS12)? → A: DS12's closed list (times, ids, attempt and
  session numbers, absolute samples, each action's `live` sub-object, media hashes, run paths, the pid and the capture
  record's run-variable members); outcome, check names, verdicts and bars stay compared. [FR-038, SC-027]
- Q: Is a take that ends `host_failed` retried (DS7)? → A: yes, on a new session from the entry state, counted
  against `retries`; a deterministic crash costs one more take and still ends `host_failed`. [FR-044, FR-045, FR-072,
  SC-004, SC-012, SC-028]
- Q: A live `load_preset` completes within `settleMs` but the next piece is refused `schedule_in_past`? → A: as
  written: `action_failed` at the live action's path, the later actions `not_run` (FORMAT.md:751 kept literally).
  [FR-024, FR-025, FR-040, SC-025]
- Q: Does a failed `closeEditor` after a completed, verified take fail the segment? → A: no: a warning; the segment
  stays `completed` and recorded, the session is aborted and the next segment opens a new one. [FR-071, SC-004]
- Q: May `--resume` be combined with `--segment`? → A: no: a usage error, exit 2, like `--dry-run --resume`; `mode`
  stays one value. [FR-013, FR-077, SC-002, SC-015]

### Session 2026-12-24 (user rulings, after lane C10's first run)

- Q: When does the demo content start, so that repeated takes render the same audio? → A: on the next whole second of
  the host's sample clock after the settle time. [DS14, Phase 9 FR-021 A-12, SC-001, SC-003, SC-019]
- Q: Are a live action's `started` and `ended` samples compared? → A: no, for live actions only; a scheduled action's
  stay compared. [DS12, FR-038, SC-027]
- Q: Does a take that failed and was retried fail SC-001? → A: no: the kept take counts, within `retries`, and every
  retry is listed; the one-frame drift bar is unchanged. [SC-001, SC-003, SC-019]

### Session 2026-12-25 (user ruling, after the poll period was measured in real takes)

- Q: Must no two polls of a take ever be more than 10 ms apart? In real takes 9 of about 7,300 gaps were longer, the
  longest 16.5 ms, with Windows not running the thread or Node collecting garbage in those looked into. → A: no: the
  engine asks every 5 ms, and at least 99 % of the gaps are 10 ms or less. The 50 ms lateness bar of a live action is
  unchanged. [FR-025]

### 2026-12-25: a recommended answer, not a user ruling

Applied by the main loop under the user's blanket approval of 2026-12-25 ("Assume I use all your recommend Answers") and
listed for the user's second look.

- Q: Does `not_run` also name an action that was sent to the host but that the engine had not seen start when the
  take ended? → A: yes; `uploads[]` gives each piece's result. This corrects the sentence "was never sent to the
  host", which did not cover a take that ends early. No code change. [FR-025, FR-040]
