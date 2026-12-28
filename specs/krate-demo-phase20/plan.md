# Implementation Plan: Krate Demo Phase 20: Effect Plugins and the Audio Input Source

**Spec:** `specs/krate-demo-phase20/spec.md` (reviewed; its "Clarifications" are planning assumptions of the main loop, not rulings of the user)
**Date:** 2026-12-27. Read against `feat/krate-demo` at `84b90fbc3`; the spec's line numbers are those of `740fb33d2`, and no code changed between the two.
**Status:** DRAFT, after the first challenge round (Review notes at the end). Nothing is implemented, built or tested. One reading was made: the parameter lists of the two plugins (3.13).

## 0. Reading guide

Paths without a prefix are below `apps/krate-demo/`. `H/` is `plugins/shared/src/presentation/helper/`, `TH/` is `tests/test_helpers/`, `EV/` is `specs/krate-demo-phase20/evidence/`, `P17/`, `P18/`, `P19/` are the
`evidence/` folders of those phases, `VG/` is `extern/vst3sdk/vstgui4/vstgui/`, `VST/` is `extern/vst3sdk/pluginterfaces/vst/`. `<p>` is a plugin's folder name, `<P>` its class name. PDn is a plan decision (section 13).

Phases 25, 22, 23 and 19 are built first and move most line numbers. **A task finds code by name** (FR-053). Names marked (P19), (P22), (P23) or (P25) do not exist in the tree today; they are taken from the plans of those phases.

| You want | Read |
|---|---|
| What is built, and in which order | 1, 8.6 |
| Where the spec is corrected, and what it has to say first | 0.2, 0.3 |
| Import and project | 3.1, 3.2 |
| Validator, time added during a play | 3.3, 3.4 |
| Metadata and catalog | 3.5, 3.6 |
| Demo host | 3.7 |
| Engine and the sound check | 3.8 |
| Timed panels, covers, probe | 3.9, 3.10 |
| Each plugin | 3.11 to 3.13 |
| Schemas and versions | 4 |
| The test behind an FR or SC | 7 |
| What the main loop and the user do | 10 |

### 0.1 Preconditions of the build stage

1. Phases 25, 22, 23 and 19 are built, and Phase 19 is closed. Task 1 checks this and returns `blocked` when one is missing (FR-053).
2. Phase 19 may be closed without Vorago. Nothing here waits for it (FR-052); only what SC-016 and FR-051 record changes.
3. `node tools/clean-test-output.js --apply` deletes `F:/tmp` and most build trees. It is not run before the last lane of this phase has passed.
4. `spec.md` holds the amendments of 0.3. Each has its own group of tasks that waits for it; everything else may start without them.

### 0.2 Corrections to the spec that this plan makes

C1 to C4 change what an FR, an SC or a decision of the spec says. They are open questions in section 13, and 0.3 lists the amendment that each one needs.

- **C1. Disrumpo's panels take longer than the time an action has. This would fail in the recording.** `expand`, `collapse` and `reset_presentation_state` are must-complete actions. The engine gives such an action exactly
  `LIMITS.settleMs` = 300 ms from its cursor time (`src/engine/segment.ts`, `#issue`, :954-966; `src/validator/limits.ts:11`) and fails it as `completed_late` afterwards (`src/engine/presentation.ts:334-337`). The spec measured
  250 to 320 ms for the panels. So a file that the validator accepts would fail in the take by chance, against S4 ("validation is the only gate").
  - Raising the limit for every plugin would change existing results (FR-008). Hurrying the animation is excluded by DS9.
  - **Resolution:** the sidecar gains one more optional member, `panelSettleTimes`: a panel and its settle time in milliseconds (301 to 5000). The catalog shows it on the panel's element as `settleMs`. Validator and engine use it for
    actions that move that panel, and 300 ms for everything else. Without the member every result is as today. Disrumpo's four band panels get 800 ms (3.3, 3.8). No FR asks for this member yet: amendment A1.
- **C2. "A highlight on it ends" is not what a covered element does today.** DS10 and the edge-case table say that the highlight on an element that a panel cuts apart ends. FR-027's normative sentence says that such an element "counts as covered". Today a
  wholly covered element keeps its highlight: it is not drawn, and it comes back when the panel closes (`plugins/shared/tests/test_presentation_helper_panels.cpp:801-817`; the validator's walk ends no highlight for a panel). A tooltip goes and a menu closes.
  - **Resolution, waits for the user's answer (A2):** the plan follows FR-027. An element without a single rectangle left behaves exactly like a wholly covered one, so helper and validator have one rule and no accepted result changes. `FORMAT.md` and the hints tell the author to clear a highlight before a panel covers it. If the
    user wants "ends", it must change for whole covers as well, and SC-009 and SC-031 would then have intended differences.
- **C3. A detail panel cannot be listed as covered by another one.** The check of Phase 18 refuses a covered element that is itself a covering panel (`src/metadata/presentation-check.ts`, `coveredElementProblems`). `coveredElements` therefore names the elements
  *inside* the lower panel. SC-018 leaves the four panel elements out on both sides (A3).
- **C4. Some touched elements must not be listed, because a listed element covers everything inside it** (`src/validator/presentation-state.ts:84-88`), and a panel can touch only a part of what is inside.
  - A band strip is 340 units high and a panel 290 (`plugins/disrumpo/resources/editor.uidesc:547`, :593), so the lower 50 units of a strip always stay free.
  - The header of band 1's detail panel has its type menu at x 117 to 217, and the panels of bands 2 to 4 begin at x 240 or 270 (`editor.uidesc:1337-1342`; `animated_expand_controller.cpp:185-203`). So they touch the header and leave the menu free.
  - **Resolution:** the four strip regions and the four header regions are pure groups: no `highlight`, `show_tooltip` or `open`. No file can point at them, so nothing is lost by leaving them out.
  - SC-018 therefore leaves out **twelve elements by name**: these eight and the four panels of C3. The test derives the set (touched, and either without one of the three actions or a covering panel), prints it, and compares it with the fixed list of twelve. A thirteenth is
    a failure, not a silent exclusion (A3).
  - **One case stays stricter than the editor.** The tab `band_N.tabs.main` is listed, because its button is touched and `select` must be refused while a panel covers it. That covers its whole content, also Morph X and Morph Y, which lie below the panel (y 314). The validator then refuses what the
    plugin would show, which is the safe direction. The test keeps these eight sliders in a second fixed list and fails on any other listed element with a child that is not touched.
- **C5. The probe would refuse FR-037.** `schema.related_parameter` compares an element's `relatedParameters` with the parameters of its view, and demands the same number (`TH/presentation_conformance_schema.h`, `compareParameters`). A knob of the
  selected node has one view parameter and names four. A panel button has one and names none, because it is not offered. The probe gets a hook that translates a view's parameter (3.10).
- **C6. The list of contract folders exists three times,** not twice: also in `tools/hooks/guard-ci-gates.js:126-139`. All three gain the folder.
- **C7. The host accepts six sample rates** (44.1 to 192 kHz, `contracts/host-protocol/process-configure.schema.json`), the run configuration any from 8000. This is so today and does not change; `import-input` refuses a rate outside the six, because the file could never be played.
- **C8. The two sides count milliseconds the same way only with a rule.** At 44.1 kHz one millisecond is no whole number of samples. The rule is in 3.3 ("Frames").
- **C9. A preset inside a running segment cannot null.** The time at which `load_preset` ends is not on the sample clock. For SC-001 (b) the smoke files therefore load their preset in the segment's entry (3.14).

### 0.3 What `spec.md` has to say before the build

**Answered.** On 2026-12-27 the user agreed to A1, A2 and A3, and said yes for Vorago. The texts are in `spec.md` (FR-056, DS10, FR-027, FR-040, SC-018 and the SCs of A1). No group waits any more. The rest of this section is kept as the record.

This plan step does not edit `spec.md`. The main loop asks the user the questions of section 13, best before `tasks.md` is written, and writes the answers into the rows below. A group that waits reads the named passages first and returns `blocked` with the missing amendment.
So no behaviour is built that `compliance.md` could not find in an FR or an SC.

| # | For | Passages | What they say, if the user agrees | Waits for it |
|---|---|---|---|---|
| **A1** | C1 | new **FR-056** in section C; SC-005, 008, 010, 011, 012; the contract rows of sidecar, snapshot and catalog | The sidecar may give a panel a settle time of 301 to 5000 ms (`panelSettleTimes`), and the catalog shows it as `settleMs`. It counts for an action that moves the panel: `expand`, `collapse`, `open`, `close` and `reset_presentation_state`, there with the longest time. The rule `settle_too_short`, the hold points, the engine's limit and the timeout given to the plugin use it. Without the member every result is as today. `FORMAT.md` and `AUTHORING.md` explain it. SCs: 300 and 5001 refused, 301 and 5000 accepted (005); a wait of 799 ms refused, 800 accepted (008); both documents name the member (010); a settle time on an element that is no panel refused, the catalog's member (011); completion at 600 ms accepted, at 801 a failure (012) | group S6b, and through it D |
| **A2** | C2 | DS10, FR-027, the edge-case row "A highlighted control is partly covered by an opening panel", Review note 5 | The highlight stays set and is not drawn; it is drawn again when the panel has closed. A tooltip goes, a menu closes | S7 |
| **A3** | C3, C4 | FR-040, SC-018 | `coveredElements` names every touched element, except the elements that offer none of `highlight`, `show_tooltip` and `open`, and the covering panels themselves, which P18 FR-010 refuses. SC-018 compares with the same exclusions, prints them, and requires exactly the twelve names of C4 | D |

- **If the answer to A1 is no,** group S6b falls away. What replaces it is the user's choice (question 2), and this plan is revised before D starts.
- **If the answer to A2 is "ends",** this plan is revised before S7: the helper and the validator's walk then end a highlight under a whole cover too, the cases at `test_presentation_helper_panels.cpp:801-817` change, and SC-009 and SC-031 get intended differences.

---

## 1. Summary

The phase has one shared part and two plugin slices.

**Shared:**

- **Project and import.** `import-input`, the record schema, the artifact kind `audio-input`, staleness by the inputs that a segment plays.
- **Demo file.** The action `play_input`, seven new rules, time added during a play.
- **Panel settle times** (C1), as one part that can be left out.
- **Metadata.** `kind`, `needsAudioInput`, `notOffered`, `resizesEditor`, the selector in `shownWhile`; the catalog's list of inputs; one snapshot comparison.
- **Demo host.** Bus types, WAV files read into memory at `process.configure`, plays on the sample clock, a 5 ms fade on every stop.
- **Engine.** Plays in the pieces, only the used inputs configured, the check against the validated hashes, one sound span per play.
- **Helper and probe.** Panels that move over time, partly covered elements, panels that resize the editor, page switches that hosts can see.
- **CI legs, documents, evidence scripts.**

**Each plugin slice:** table, texts and adapter behind `KRATE_PRESENTATION_API`; tests; sidecar; lanes B20 and M20; examples and smoke file; the null test of lane M20; lane R20; closing task. Iterum comes first: it has no panel, so it proves the input alone.

**What does not change:** the version of any schema, the Presentation API 1.0 wire, any `process()`, parameter, preset, state byte or `editor.uidesc`. No npm package or library is added.

**Size.** Disrumpo has 597 mapped parameters, 120 presets and an estimated 1000 elements (3.12). Its catalog will be the largest or second largest of all. Risk K1.

---

## 2. Architecture

### 2.1 How a sound file reaches the plugin

```
sound file --krate-demo import-input--> inputs/<name>.wav + inputs/<name>.json     (FFmpeg, once)
                                              |
        export-pack reads the records ------->| catalog.json: audioInputs
        validate reads the records ---------->| rules, frames, silent stretches
        run: compares the WAVs with the validated hashes before a host starts; input_not_current on a difference
              |
   segment.ts  process.configure { audioInputs: [name, path] }   only those of the segment
              |                     UI thread: reads and checks the WAVs into memory
   pieces.ts   schedule.upload  { kind: 'audioInput', sample, input, firstFrame, frames, gain }
              |                     IPC thread: checks names, ranges and overlap
   process_loop.cpp                 audio thread: InputPlayer copies into bus 0 on the sample clock
              v
   plugin -> output WAV -> verify.ts: at least one audible window in each play's span
```

### 2.2 How a timed panel moves

```
expand -> provider: may this panel move now?  panelCanMove(): no -> element_not_shown, nothing was set
              yes -> end menus and tooltips on what the move hides
                  -> adapter.movePanel(): sets the parameter on the controller, no performEdit
                       -> AtPosition -> completed
                       -> Moving     -> pending, PendingWork::PanelMoved
   tick -> live view at its final rectangle? -> completed, overlays drawn again, one state event
        -> opposite request or a click       -> cancelled / superseded
        -> cancel_operation                  -> cancelled, without superseded; the panel goes on by itself
        -> timeoutMs                         -> operation_timeout, the panel goes on by itself
        -> editor closes                     -> editor_closed
```

### 2.3 Threads and processes

| Code | Thread |
|---|---|
| Presentation helper, both adapters, Disrumpo's animation | the plugin's UI thread, which in the demo host is the main loop of the host process |
| `loadInputs` (file access, allocation, checks) | host UI thread, inside `process.configure`, before a run |
| Check of an `audioInput` entry | host IPC thread, as for notes (`validateUpload`) |
| `InputPlayer`: copying, gain, fades | host audio thread; allocates nothing, locks nothing, opens nothing |
| Import, validation, engine | Node, one process |

The loaded samples are immutable. The IPC thread and the audio thread only read them. A run holds its own share of the set that it was started with, so a later configure can never free what the audio thread reads (3.7, "Who owns the samples").

---

## 3. Modules

### 3.1 Import: `src/input/`, `src/cli/import-input.ts`

**`src/narration/decode.ts`, `src/narration/import.ts`:** `probeArgs`, `decodeArgs` and `decodeVoice` get their limits as a parameter instead of reading constants. The import of inputs calls them; nothing is copied (FR-002).

```ts
export interface DecodeTarget { readonly sampleRate: number; readonly maxSeconds: number }
export const VOICE_TARGET: DecodeTarget;                                     // today's values, 48000 Hz
export function decodeArgs(format: string, file: string, sampleRate: number): readonly string[];
export async function decodeVoice(run: RunAudioTool, tools: { ffmpeg: string; ffprobe: string }, file: string, format: string,
  target: DecodeTarget = VOICE_TARGET): Promise</* the result of today, :171-173 */>;
```

- Callers of today pass nothing and get today's arguments byte for byte; the voice tests pin that.
- `measureVoice` is not used and not changed. It has one refusal, `voice_empty`, for no samples, a non-finite sample and silence, and it counts at 48 kHz (`src/narration/import.ts:27-68`). The import of inputs has to name the first two apart and works at six rates.
- The output limit in bytes follows from rate and seconds.

**`src/input/measure.ts` (new, pure):**

```ts
export interface SilentStretch { readonly firstFrame: number; readonly frames: number }
export const SILENT_AMPLITUDE = SILENCE_THRESHOLD;     // -60 dBFS, imported from the voice import's constants
export type InputMeasurement =
  | { readonly ok: true; readonly frames: number; readonly peak: number; readonly silentStretches: readonly SilentStretch[] }
  | { readonly ok: false; readonly reason: 'unreadable_audio' | 'not_finite' | 'input_is_silent' };   // no samples; NaN or infinity; nothing above -60 dBFS
/** One pass over the converted, interleaved samples. */
export function measureInput(samples: Float32Array, channels: 1 | 2, sampleRate: number): InputMeasurement;
```

A run counts from 50 ms (`frames × 1000 ≥ 50 × sampleRate`, whole-number arithmetic) or when it ends on the last frame.

**`src/input/record.ts` (new):** reads and writes `inputs/<name>.json`; checks `schemaVersion` before the schema.

```ts
export interface AudioInputRecord { readonly schemaVersion: 1; readonly id: string; readonly description: string;
  readonly source: { readonly fileName: string; readonly sha256: string; readonly container: string; readonly codec: string };
  readonly stored: { readonly sha256: string; readonly sampleRate: number; readonly channels: 1 | 2; readonly frames: number; readonly lengthMs: number };
  readonly peak: number; readonly silentStretches: readonly SilentStretch[]; readonly ffmpegVersion: string }
/** Records and files of a project, each file compared with its record. Never throws for one bad input: it says which and why. */
export async function readInputs(projectDir: string, fs: ProjectFs): Promise<readonly InputState[]>;
export type InputState = { readonly name: string; readonly record: AudioInputRecord | null; readonly sha256: string | null;   // of the WAV's bytes as read now
  readonly problem: null | 'missing' | 'changed' | 'unreadable_record' };
```

`lengthMs` is rounded down to a whole millisecond, so `sourceStartMs + durationMs ≤ lengthMs` is always inside the file.

**`src/cli/import-input.ts`,** on the pattern of `import-voice.ts`: parse, load the project, look for a running lock, convert and measure in memory, take the lock and look again, write the WAV (`writeBinaryAtomic`) and then the record (`writeFileAtomic`), record both in the
manifest, release the lock. Any refusal before the lock leaves the folder untouched.

| Refusal | When |
|---|---|
| `invalid_input_id`, `invalid_description` | form of the ID; 1 to 200 characters |
| `input_exists`, `too_many_inputs` | without `--replace`; a 17th input |
| `input_file_missing`, `unsupported_input_format`, `unreadable_audio` | missing; extension or decoder; cut off or not decodable |
| `unsupported_channels`, `input_too_long` | more than two; above 120 s |
| `not_finite`, `input_is_silent` | from `measureInput`: a NaN or an infinity; nothing above -60 dBFS |
| `unsupported_sample_rate` | the run configuration's rate is none of the host's six (C7) |
| lock held | exit 6, the text of `lockHeldLine` as for `import-voice` |

- The file types are those of the voice import (`INPUT_FORMATS` in `src/narration/constants.ts`: wav, flac, mp3, m4a). "A format that FFmpeg cannot decode" is judged inside this list, because the format is always named to FFmpeg and never guessed.
- The warning at full scale is `peak ≥ 1`. The stored samples are the converted ones.
- `--replace` keeps the ID and needs a description again.

### 3.2 Project: `src/project/`

- `kinds.ts`: `ARTIFACT_KINDS` gains `audio-input`, before `validation-report`, so that a walk in list order knows the inputs before everything that reads them. New `KeyDomain` `'audio-input'`: the input's name. It gives no "not recorded" lines in `status`: an input that nobody imported is no
  missing artifact.
- New form of a rule input: `{ type: 'played', kind: 'audio-input' }`, recorded as the existing `set` record, in name order. It is the last input of its rule, so the order in which problems are found stays (FR-049 of Phase 4).
  - For the three **replay kinds** it holds the inputs that the segment's `play_input` actions name.
  - For the **`validation-report`** it holds those of all segments. The report's verdict depends on the length and the silence of each file, so a replaced input must make the report stale. Without this it would stay `current` and go on gating recordings (`src/project/record.ts:284-308`).
  - It names only inputs that are recorded and whose WAV is as recorded. So a report with `unknown_audio_input` or `audio_input_unusable` can still be written. It has errors and gates nothing, and it becomes stale when the input is imported.
  - **When nothing is played, nothing is recorded**, so the manifest of a project without inputs is unchanged (FR-004).
- The artifact is the pair of files. The manifest holds the WAV's hash; the record holds the same hash, so a changed record or WAV is found by either.
- `project.schema.json`: the enums `kind` and `keyedKind` gain `audio-input`.
- **The verdict is bound to the files that were judged.** `AudioInputFacts` carries the SHA-256 of the WAV that the facts were read from. `validateDemo` copies the ID and hash of every played input into the `ValidatedDemo`. Everything later compares the WAV with **that** hash, never with the record on
  disk, because an import between the two leaves a WAV and a record that agree with each other but were never validated.
  - `recordValidation` step (5b) compares the manifest's hashes of the played inputs with the validated ones, as it does for the snapshot. New result step `audio_input_changed`; `validate` prints it, `run` stops with `input_not_current`.
  - `run` compares after it has taken the lock, and again at step 0 of each attempt (3.8). `import-input` needs the same lock, so nothing can be imported in between.

### 3.3 Validator: the action and its rules

**`types.ts`:** `ACTION_KINDS` gains `play_input`; its entry in `TIMING_CLASS` is `fixed`.

**Frames** (C8). One function, used by validator, compiler and host adapter:

```ts
/** src/validator/input-frames.ts: the frames that a play takes from its file. Independent of when the play starts. */
export function playedFrames(input: { readonly frames: number; readonly sampleRate: number }, sourceStartMs: number, durationMs?: number):
  { readonly firstFrame: number; readonly frames: number };   // frames may reach past the end: the rule says so
```

- `firstFrame = round(sourceStartMs)`, `last = round(sourceStartMs + durationMs)`, both in samples; without `durationMs` the last frame is the file's end. It does not depend on the play's start, so a hold cannot change it.
- A play's end on the time line is `atMs + frames × 1000 / sampleRate`, a real number.
- Two plays that touch in milliseconds can meet one sample apart after rounding at 44.1 kHz. The compiler then shortens the first by that one frame. The validator does not report it, and the host never sees an overlap. At 48 and 96 kHz nothing rounds.

**`semantic-input.ts` (new, pure):** the six input rules. The gate gives it the project's inputs through `ValidationContext`:

```ts
export interface ValidationContext { /* ... */ readonly audioInputs?: readonly AudioInputFacts[] }
export interface AudioInputFacts { readonly id: string; readonly sha256: string | null; readonly frames: number; readonly sampleRate: number;
  readonly silentStretches: readonly SilentStretch[]; readonly usable: boolean; readonly why?: 'missing' | 'changed' | 'other_sample_rate' }
// ValidatedDemo gains: the inputs that the file plays, by name order; [] when it plays none (3.2)
//   readonly audioInputs: readonly { readonly id: string; readonly sha256: string }[];
```

| Rule | Allowed values and hint |
|---|---|
| `plugin_has_no_audio_input` | only plugins of kind `effect`; for a snapshot without `kind`: run `krate-demo metadata` again |
| `unknown_audio_input` | the nearest IDs, as for presets; for an empty project the import command |
| `audio_input_unusable` | the reason and the `import-input --replace` command |
| `audio_input_past_end` | the last possible `durationMs`, or `sourceStartMs` |
| `audio_input_silent` | names the stretch in milliseconds; a play is refused when its range of frames lies in one stretch |
| `audio_input_overlap` | the two paths and the earliest start |
| `panel_resizes_editor` | 3.5 |

One finding per cause: an unknown input gives no further finding of this list for that action. Order of the checks: kind, unknown, unusable, past end, silent, overlap.

**Rules that change.**

- `timeline.ts`: `ResolvedSegment` gains `plays`, each with its path, start, end and `soundsUntilMs`. `segment_not_ended` reads only `resolved.notes` today (:377); it now reads `plays` in the same way. The release is the one of `releaseModel` (:20-32), which notes use: the reported tail, 0 ms for a tail
  of 0, and `releaseAllowanceMs` for an infinite or unknown tail.
- **A play during `load_preset`** is treated as a held note is: it goes on, and no rule refuses it. `transition_crosses_state_change` looks at ramps and sweeps only (:316-328). A play that starts inside the settle time of a `load_preset` gets `settle_too_short`, as a note does, because both are `fixed`.
- `quality.ts`: "sound" is a list of intervals. Plays always count. Notes count unless `needsAudioInput` is true. `change_not_heard` and `feature_not_demonstrated` read that list.
- `duration_out_of_limits` gets the limits `inputDurationMsMin` 100 and `inputDurationMsMax` 120000 in `limits.ts`. `levelDb` and `sourceStartMs` are held by the schema.
- The seven texts live in `rules.ts` and `tables.ts`; `FORMAT.md` prints the same registry.

**Panel settle times** (C1, after A1; all of it is group S6b).

```ts
/** src/validator/settle.ts: how long an action may take. 300 ms, or the longest settle time of a panel that it moves. */
export function settleMsOf(action: ResolvedAction, before: PresentationState, catalog: CatalogIndex): number;
```

- It looks at what the action moves in the state that the walk follows: `expand`, `collapse`, their synonyms `open` and `close` on a panel, and `reset_presentation_state` with the longest time of the panels that the reset moves. An action that moves nothing keeps 300 ms.
- It replaces `LIMITS.settleMs` in three places of `timeline.ts`: `quietBefore` (:86; `firstRunningBefore` after P22), `holdable` (:267) and `settle_too_short` (:341-345). The finding says the number that counts.
- `LIMITS.settleMs` and the typed literal in `presentation-state.ts:17` stay.

### 3.4 Time added during a play (FR-054)

Today no hold point may lie in sounding material. Phase 22 has replaced the test by `firstRunningBefore` and gives hold time in `narration-plan.ts`. The change, all pure functions:

```ts
/** A play around a hold point: the point may take at most what the play's file still has. */
export interface HoldBudget { readonly playPath: string; readonly leftMs: number }        // rounded down
// HoldPoint gains: readonly budget?: HoldBudget
```

- **Which points.** `liveHoldPoints` stops counting a running play as sounding and gives the point its budget. A point with `leftMs` 0 is not offered; so none in a play without `durationMs`. A point in the tail of a play is refused like one in a note's release. Both use one rule for
  `validate`'s `holdable`.
- **Sharing.** The plan gives time to points in file order. For a point with a budget it gives the wanted time only when it fits into what the play has left, else nothing, and the time goes to other points. It never gives a part. Frozen-picture time uses the same points and budgets.
- **Order with P22's "wait until the narration ends".** Such a wait asks for one fixed time. Inside a play it takes the time from the budget like any other; when it does not fit, it is refused with the finding that P22 has for a point that cannot be held.
- **Applying.** `apply-holds.ts` adds to every play that contains the point the hold's time to its duration. Items after the point move as today. `checkHolds` calculates the budgets again and refuses a plan that breaks one, so a stored plan from another state cannot slip through.
- **One play at a time** is guaranteed by `audio_input_overlap`, so a point has at most one budget.
- `voice validate`, `compile`, `run` and the marker list call the same two functions.

### 3.5 Metadata: `src/metadata/`

**Kind.** `views.ts` gets `pluginKind(buses)`: `effect` when `audioInputs` has an entry of type `main`, else `instrument`. A reply in which a bus has no type refuses the generation with `bus_type_missing` and says to build the host again. `kind` stands once in the snapshot, in the authoring
view (PD4).

**Sidecar** (`sidecar.ts`), all optional; an absent member stays absent, so no `contentHash` moves:

```json
"needsAudioInput": true,
"notOffered": [
  { "vstId": 61445, "reason": "view_switch", "elementIds": ["band_1.detail"] },
  { "vstId": 61454, "reason": "mirror" }
],
"resizesEditor": ["modulation"],
"panelSettleTimes": [{ "elementId": "band_1.detail", "settleMs": 800 }],
"shownWhile": [{
  "elementIds": ["band_1.detail.tube"],
  "selector": { "parameterId": "band_1.selected_node", "cases": [
    { "value": "Node A", "parameterId": "band_1.node_a.type" },
    { "value": "Node B", "parameterId": "band_1.node_b.type" } ] },
  "values": ["Tube"]
}]
```

| Refusal | When |
|---|---|
| `needs_input_without_input` | `needsAudioInput: true` on a plugin of kind `instrument` |
| `not_offered_unknown`, `_automatable`, `_read_only`, `_hidden`, `_mapped`, `_duplicate` | FR-013, one each |
| `not_offered_element_unknown` | a view switch without elements, or with one that the presentation schema has not as a tab or panel |
| `resizes_editor_not_a_panel`, `settle_time_not_a_panel` (S6b) | the element is no panel, or is unknown |
| `selector_case_missing`, `selector_case_unknown`, `selector_value_unknown` | a value of the selector without a case; a case for a value that it has not; a value that one of the chosen parameters has not |
| the `condition_*` codes of P19 | for the selector's parameter and each chosen one |

- `join.ts` and `drift.ts` take `notOffered` out of "every visible parameter is mapped". The report has a table with ID, title and reason.
- `notOffered` is kept in the snapshot's adapter view, so a later change of the plugin is found as drift. It is not in the authoring view and not in the catalog.
- Without a presentation schema `resizesEditor` and `panelSettleTimes` are left out with a line in the report, as `coveredElements` and `shownWhile` are.

**Conditions with a selector.** `condition-values.ts` (P19) answers values per parameter; both the selector and the chosen parameters join its parameter set. One new function decides:

```ts
export type ConditionAnswer = { readonly holds: boolean } | { readonly unknown: string };   // the parameter to set, by its ID
export function judgeCondition(condition: ShownWhile, values: ReadonlyMap<string, KnownValue>): ConditionAnswer;
```

Selector unknown: the answer names the selector. Selector known and the chosen parameter unknown: it names the chosen one. `visibleIn` and the walk call it for both forms. `condition-sampling.ts` samples all of these parameters for each preset.

**`panel_resizes_editor`** (FR-017) is judged in `presentation-walk.ts`: `apply(step)` gives the state before and after an action. When the expanded state of a panel with the mark differs, the action is reported, whatever its name. A second check compares the entry states of all segments.

**Snapshot comparison** (FR-016): `tests/helpers/compare-snapshot.ts`

```ts
/** Empty: equal. `kind` is ignored only when the committed snapshot has none. The content hash and the plugin's build facts are compared as `comparable()` does today. */
export function snapshotDifferences(committed: PluginMetadata, made: PluginMetadata): readonly string[];
```

It takes over `comparable()` of `metadata-seraphis.test.ts:106-113`. All `metadata-*.test.ts` files use it, and their own copies go. The content hash covers `kind`, so it is recalculated without `kind` in that one case.

### 3.6 Catalog and pack: `src/authoring/`

- `catalog.ts`: `kind` and `needsAudioInput` as the snapshot has them; the selector form on elements; `resizesEditor: true` and `settleMs` on a panel element. For an effect also `audioInputs` and the action row `play_input`. **For an instrument and for a snapshot without `kind` neither is written**,
  so old catalogs stay byte-identical (SC-009).

```json
"audioInputs": [{ "id": "input.drum_loop", "description": "Drum loop, 120 BPM", "lengthMs": 12000, "channels": 2,
  "peakDbfs": -3.1, "silentStretches": [{ "fromMs": 480, "toMs": 1000 }] }]
```

- A stretch is rounded inward; one that is empty after rounding is left out. `peakDbfs` has one decimal, rounded up.
- `complete.ts` compares the list with the project's records.
- `export.ts`: an empty list for a plugin that needs an input gives the warning with the import command, exit 0.
- `examples.ts`, `build-pack.ts`: `authoring/examples/<p>/` of an effect is validated with the committed `authoring/examples/example-input.json`. **It is an input record** (`contracts/audio-input/audio-input.schema.json`, version 1) with invented hashes: ID `input.example_loop`, 12 s, two channels, 48 kHz, no silent
  stretch. It is read through `src/input/record.ts`, so the version check of 4.1 holds for it too, and no second form of these facts exists. There is no WAV beside it, and the validator is given its facts as usable. Its content is not in the pack; the pack's text says that the ID is invented.
- `play_input` joins the action kinds only for plugins whose catalog has the row, so no instrument needs a new example.

### 3.7 The demo host

**`host/src/input_source.{h,cpp}` (new)**

```cpp
namespace Krate::DemoHost {

/// One WAV in memory. Interleaved 32-bit float. Immutable after loading.
struct LoadedInput { std::string name; std::uint32_t channels = 0; std::uint64_t frames = 0; std::vector<float> samples; };
using LoadedInputs = std::vector<LoadedInput>;

struct InputRequest { std::string name; std::filesystem::path path; };
/// UI thread, before a run. Reads all files or none. Outcome and HostError: errors.h, as parseConfigure uses them.
[[nodiscard]] Outcome<std::shared_ptr<const LoadedInputs>> loadInputs(std::span<const InputRequest> requests, std::uint32_t sampleRate);

/// What the audio thread plays next. Made by the audio thread from an applied entry and the run's own set of inputs.
struct InputPlay { const LoadedInput* source; std::uint64_t firstFrame; std::uint64_t frames; float gain; };

/// Copies plays into the main input bus. Audio thread only; no allocation, no lock.
class InputPlayer {
public:
    void prepare(std::uint32_t sampleRate) noexcept;                                  // before the run; sets the fade length
    void beginBlock(Steinberg::Vst::AudioBusBuffers* bus, std::int32_t frames) noexcept;
    void start(const InputPlay& play, std::int32_t offset) noexcept;                  // renders the play before it up to `offset` first
    void beginRelease() noexcept;                                                     // panic and stop
    void endBlock() noexcept;                                                         // renders the rest, sets the silence flags
    [[nodiscard]] bool isPlaying() const noexcept;
    [[nodiscard]] std::uint32_t releaseFramesLeft() const noexcept;
};
}
```

- **The loader** walks the chunks of a RIFF/WAVE file. It takes `fmt ` (32-bit float: tag 3, or extensible with that subtype) and `data`, and skips every other chunk, `fact` included. The importer writes the 58-byte header of `floatWavHeader`, in which `fact` stands between the two
  (`src/narration/wav-writer.ts`). A chunk that reaches past the file's end is `input_cut_off`.
  - Order: size of the file, header, channels, rate, frame count against 120 s, then the allocation, then the samples. Finiteness by `Krate::DSP::detail::isFinite` (`dsp/include/krate/dsp/core/db_utils.h`), the only test the repo allows. The host gets `dsp/include` as a private include folder for this
    header; it does not link KrateDSP.
- **Refusals** of `process.configure`: `invalid_configuration` (-32020), the error that `parseConfigure` gives today, with the path `/params/audioInputs/<i>`. `data.reason` is one of `input_name_invalid`, `input_name_twice`, `input_path_not_absolute`, `input_missing`, `input_format`, `input_sample_rate`,
  `input_channels`, `input_too_long`, `input_not_finite`, `input_cut_off`, `input_too_large` (the allocation failed). The former configuration stays in force.
  - The count (more than 16), the names and `is_absolute()` are checked for all entries before any file is opened. A relative path would be read from the host's working directory; `process.start` refuses one for `wavPath` in the same way (`host/src/host_methods.cpp:302-303`).
- `process.configure` runs under the busy scope that a long UI call uses, so heartbeats name it. The adapter gives the call the long timeout (30 s) when it has inputs.

**Who owns the samples.** Uploads are accepted while the host is stopped and wait in `queue_` (`process_loop.cpp:427-441`), and a configure does not empty that queue. So a queued play can meet another set of inputs than the one it was checked against.

- The configuration holds a `shared_ptr<const LoadedInputs>`, swapped under `scheduleMutex_`, which an upload holds too. `RunResources` takes its own share at the start and gives it back on the UI thread after the audio thread has ended.
- **An entry never holds a pointer.** It holds the input's name through an index into its batch's names, the first frame, the frames and the gain.
- `checkQueueLocked` (:566-584) judges every queued play again at `process.start`, as it does for parameters and their `dumpIndex`: active main bus, name, range, gain and overlap, against the set that is configured **now**. On success it writes the index into that set. Otherwise the start is refused with the
  reason that an upload would give (table below), the upload's ID and the entry's index, and no block is processed.
- `configure` itself refuses nothing for a queued play. The next configure may bring the input back, and the start is the one place that every way goes through.
- A play that is uploaded during a run is resolved against the run's set. That set cannot change, because `process.configure` is refused while a run is active (:518-520).

**Rendering**, per sample `k` of a play: `gain × fade(k) × file[firstFrame + k]`.

- Fade length `round(0.005 × rate)`. Fade in, linear, only when `firstFrame > 0`. Fade out only when `firstFrame + frames` is before the file's end. When a play is shorter than two fades, both factors are multiplied.
- `beginRelease` puts a third linear factor on the play from the first sample of the block in which it is called, and ends the play when it reaches 0. After it the bus is exactly zero.
- Mono file: to all channels. Two channels into a mono bus: `0.5 × (l + r)`. Two channels into a wider bus: the first two channels.
- `gain` is a factor (0 to 1); the adapter calculates `10^(levelDb / 20)`. At `levelDb` 0 it is exactly 1 by a branch.

**`process_loop.cpp`.** `runProcess` writes zeros and silence flags into every input bus today (:1713-1721). New order in a block:

1. After `r.params.clear()` the loop zeroes all input buses and sets their flags, as now, and calls `beginBlock` for bus 0 when it is an active main bus.
2. On a panic, and on the first block of a stop, `beginRelease()`. Both already drop every entry that has not been applied (`cursor.dropAll`).
3. `applyEntry` gets the case `ScheduleEntry::Kind::AudioInput`: `player.start(...)` and a log record.
4. `endBlock()` before `process()`. It clears the silence flags of bus 0 only when it wrote a sample.

`runProcess` then no longer touches the input buffers. The plugin gets the same zeros and flags as today when nothing plays; `process_test.cpp` pins that.

- **Stop with a tail of 0** (FR-022). The loop processes the stop block and then `tailLeft` blocks. On a stop with a running play: `tailLeft = max(r.tailBlocks, ceil(releaseFramesLeft / blockSize))`. The fade starts in the stop block, so the last block is silent. Without a play the line is as today.
- `schedule.clear` drops batches that are not applied. A running play lives in the player, not in the cursor, so clear alone does not end it, and the panic after it does. The order in `src/engine/cleanup.ts:76-84` stays.

**`schedule.{h,cpp}`, `capacity_ledger.{h,cpp}`.** New kind `AudioInput`. `UploadContext` gains the loaded inputs and whether the main input bus is active. Whole or nothing, on the IPC thread:

| Refusal (`InvalidParams`, path `/params/entries/<i>/...`) | When |
|---|---|
| `no_audio_input_bus` | bus 0 is no active main bus |
| `unknown_input` | name not loaded |
| `input_range` | no frames, or the range ends past the file |
| `input_gain` | below 0 or above 1 |
| `input_overlap` | meets a play of this or an earlier upload. The ledger keeps the plays that are still ahead, as it does for slates; clear and panic remove them |

**`plugin_session.cpp`.** `busesOf` (:444-455) adds `type` from `BusInfo::busType` (`VST/ivstcomponent.h:82-85`, :102). The activation (:321-339) also activates audio input 0 when it is `kMain`. An instrument without a main input gets the same calls as before; SC-004 compares the `setupCalls` list.

**Version.** `host/CMakeLists.txt`: the host's version goes from 0.4.0 (P25) to 0.5.0. `host.ready` gains no member: an older host refuses the new parameters by name.

### 3.8 The engine and the host adapter

- `src/host/types.ts`: `ScheduleItem` gains `{ kind: 'audioInput'; atMs: number; inputId: string; firstFrame: number; frames: number; levelDb: number }`; `ProcessConfiguration` gains `audioInputs?: readonly { name: string; path: string }[]`; `PluginInfo.buses.audioInputs[]` gains `type?`.
  `adapter.ts` (`configure`, `#upload`) translates. `client.ts` uses the long timeout for a configure with inputs.
- `compile.ts`: a play becomes an item in the piece in which it starts. `pieces.ts`: the item moves by the piece's base time like a note (`rebasedMidi`), and `earliestMs` counts it. The play itself is not cut at a piece's end: it is one entry, and the pieces after it do not touch it. The one-frame rule of
  3.3 is applied here.
- `segment.ts` (`#runTake`): `process.audioInputs` = the inputs of this segment, by name order; no member when it has none.
- `run.ts`: the context is read before the lock is taken (:145-190), and stage 2 uses it again. So `preconditions`, which runs under the lock and before any host, hashes the WAV of every input that the file plays and compares it with the hash in the `ValidatedDemo` (3.2). A difference, a missing file or
  another rate: `input_not_current`, exit as for other stale inputs. Step 0 of each attempt compares again with the same hash, as it does for the demo file, because the host reads the WAV at each configure.
- `execution-log.ts`: the action record of a play gains `audioInput: { inputId, sha256, startSample, firstFrame, frames, levelDb }`. The deterministic view keeps it, with the sample relative to the segment.
- **Settle times** (C1, group S6b): `LiveAction` gains `settleMs?: number`, written by the compiler from `settleMsOf`. `#issue`, `#settle` and the timeout given to the plugin use it, else `LIMITS.settleMs`. The latency limit `LATE_MS` stays.

**The sound check** (FR-024). `TakeContent` gains `soundSpans?: readonly { startSample: number; endSample: number; label: string }[]`.

- A span goes from the play's start to its end plus the tail, at most to the next play's start or the segment's end. The tail is that of `releaseModel` with the loaded plugin's `PluginFacts`, as for a note.
- `src/capture/verify.ts` (`verifyAudio`) asks for one 50 ms window above the floor in each span. A miss gives `audio_invalid` and names the label, "play_input at /segments/0/actions/3 (input.drum_loop)". Windows are cut to the span; a span shorter than 50 ms is one window.
- With `needsAudioInput` notes give no audible intervals and do not set `soundExpected` (`#finishTake`, `audibleIntervals`). Otherwise notes work as today, also beside a play.

### 3.9 The helper: panels that move over time (`H/`)

**`presentation_editor_adapter.h`:**

```cpp
/// Whether `panel` can take this position now. Asked before anything is changed. False: the request ends as element_not_shown.
[[nodiscard]] virtual bool panelCanMove(std::string_view /*panel*/, bool /*expanded*/) const { return true; }
/// Whether the panel takes time to arrive. False (the default): it must be at its position when movePanel returns, as today.
[[nodiscard]] virtual bool panelMovesOverTime(std::string_view /*panel*/) const { return false; }
/// The editor's design height with the panel at this position; empty: the panel does not resize the editor.
[[nodiscard]] virtual std::optional<VSTGUI::CCoord> editorHeightWith(std::string_view /*panel*/, bool /*expanded*/) const { return std::nullopt; }
```

**`presentation_editor.{h,cpp}`:** `PanelMove { AtPosition, Moving, NotMoved, NotShown }`. `ShapeNotServed` goes from both enums (`PanelMove`, `ShownResult`).

- `movePanelTo` (:253-278): `panelCanMove` false gives `NotShown` and nothing is set. Then `adapter.movePanel`. Then `panelIsAt` (:61-79), which reads the live view: true gives `AtPosition`; false gives `Moving` for a panel that moves over time, else `NotMoved` as today (`panel_not_moved`).
- `panelIsAt` also compares the height of `frameDesignRect` (`plugins/shared/src/ui/editor_zoom.h`) with `editorHeightWith`, so a panel in an editor that a host did not resize is not "arrived".
  - **Within 1 design unit, not exactly.** The window has whole pixels: `requestResize` rounds down (`VG/plugin-bindings/vst3editor.cpp:634-635`). At 125 % a height of 830 becomes 1037 pixels, which reads as 829.6; at 175 % about 829.7. An exact comparison would end as `panel_not_moved` at both zoom steps
    although the editor did resize. The panel changes the height by 230, so 1 unit cannot hide a missing resize.
  - **Only the height.** Disrumpo's window can be 834 to 1400 wide, and its panel keeps the width that it finds (`visibility_controllers.h:326-338`).

**`presentation_bindings.cpp`** (`shownPart`, :322-366): today the function cuts each open panel out of the element's rectangle. When no single rectangle is left it answers "not served", and the panel's move is refused. Now it answers "nothing shown" there, as for a wholly
covered element (FR-027). The member `ShownPart::served` and its callers go.

- An element of which a panel leaves **one** whole rectangle is shown with that smaller rectangle, as today. FR-027 speaks only of the other case, and so no result of another plugin changes (FR-030).
- For such an element the validator is stricter than the plugin: `coveredElements` names every touched element (FR-040, SC-018), so a file can not point at it while the panel is open. That is the safe direction: what the validator accepts, the plugin serves.
- The panel itself and what is inside it are never covered by it; a panel that is drawn later covers the earlier ones, as today.

**`presentation_provider.{h,cpp}`:** `PendingWork::Kind` (P19) gains `PanelMoved`, with the panel, the wanted position and the operation.

| Event | Result |
|---|---|
| tick, `panelIsAt` true | `completed`; overlays and rectangles are read again; one state event |
| request for the position it is moving to | a second operation that waits for the same arrival; both complete |
| request for the opposite position | the first ends `cancelled`, reason `superseded`, before the adapter is called. The second waits for its own position. So the short moment in which VSTGUI puts the view at the cancelled move's end (`VG/lib/animation/animations.cpp:67-79`) is never judged for the first |
| a person's click: the adapter's `panelIsExpanded` no longer is the wanted position | the same `cancelled`, `superseded`; the arrival gives one state event |
| `cancel_operation` for the waiting operation | It ends `cancelled` with `operation_cancelled` and **without** the reason `superseded`. The plugin is not touched: the panel arrives by itself, and its arrival gives the one state event. A second operation that waits for the same arrival stays pending and completes. Changes of a `set_presentation_state` that had not begun are answered as not applied. This is `stopReason` of today (`presentation_provider.cpp:927-938`), applied to `PanelMoved` |
| `timeoutMs` over | `operation_timeout`; the plugin is not touched |
| editor closes | `editor_closed`; the pending entry goes before the views do |
| `set_presentation_state` with several changes | the changes go on after the arrival, in their order; the answer has one result per change |
| `reset_presentation_state` | completes when every panel has arrived |

- While a panel moves, a request on an element inside it or under it waits for the arrival and then runs with the time that is left. When the arrival is not seen in time it ends with `operation_timeout`.
- The panel's `expanded` in the state is the last position at which it stood still. It changes once, at the arrival. A panel that leaves with its band changes at that tick (D-170).
- **After opening:** `onEditorOpened` delivers the deferred updates and a timed panel can start to shrink unseen (spec, "how a detail panel moves"). The first state counts such a panel as moving, reports it collapsed because the adapter's flag says so, and serves requests on it after the arrival.
- The provider asks `panelIsAt` in every tick; the tick is the 10 ms or slower one that drives everything today. No timer is added.

### 3.10 The probe (`TH/presentation_conformance_*.h`)

New optional hooks:

```cpp
/// Switches the plugin's panel animation on or off for the open editor. Without it a timed panel is not judged as timed.
std::function<void(bool on)> setPanelAnimation;
/// Panels (element IDs) that take time.
std::vector<std::string> timedPanels;
/// The panel's live height and width in design units, read from the view; empty when it is not shown.
std::function<std::optional<VSTGUI::CPoint>(const std::string& elementId)> livePanelSize;
/// FR-029: may hosts automate it? Empty: no such parameter.
std::function<std::optional<bool>(std::uint32_t id)> isAutomatable;
/// A listed page switch, judged by the real processor: a fresh Processor gets `value` for `id` through inputParameterChanges in its
/// first process() call, renders 1 s of sound (an effect with an input, an instrument with a note), then writes its state.
struct SwitchRun { std::vector<std::uint8_t> componentState; std::vector<float> output; };
std::function<SwitchRun(std::uint32_t id, double value)> runProcessorWith;
/// C5: the parameters that a view with this parameter stands for. Empty optional: itself. Empty list: none.
std::function<std::optional<std::vector<std::uint32_t>>(std::uint32_t viewParameter)> parametersShownBy;
```

New checks, each with a planted defect in `fixture-plugin/tests/fixture_conformance_negatives_*` or in `shared_tests`:

| Check | Finds |
|---|---|
| `panels.pending` | an operation that is `completed` while the live size is between the ends, or never completes |
| `panels.between_seen` | no size strictly between the ends was ever seen in a direction |
| `panels.superseded` | a reversed operation that is not `cancelled` with `superseded`, or a second one that does not complete at its own end |
| `panels.cancelled` | after a cancel during a move: an operation that is not `cancelled` with `operation_cancelled`, or that says `superseded`; a second operation for the same arrival that does not complete; a panel that does not arrive |
| `panels.timeout`, `panels.closed` | another end than `operation_timeout` or `editor_closed` |
| `audio.page_switches` (P19, extended) | a listed switch that can be automated, that the processor saves, or that changes the sound |

- **Page switches.** P19 asks `isHiddenAndNotAutomatable`. A switch that fails it is accepted when `isAutomatable` says false **and** the processor neither saves nor uses it. This is the only automatic guard left once "hidden" is dropped, so it must be able to fail:
  - Setting the value on the controller would prove nothing. Without a host edit it never reaches the processor, and the component state comes from `Processor::getState` alone, so the bytes would be equal for every parameter.
  - So the probe calls `runProcessorWith(id, 0)` and `(id, 1)`. The state bytes must be equal ("not saved"), and the two outputs must null to at most -80 dB ("not used by the processor"). An output without an audible window is a finding too, because silence nulls with silence. A missing hook with
    a listed visible switch is a finding.
  - **Planted defects:** the fixture's real processor with a parameter that it saves (`kBypassId`, `fixture_processor.cpp:222-229`), for which only `isAutomatable` is made to say false; and one that it uses and whose state bytes the case makes equal, so that the finding can only come from the sound.
- The first move after `setPanelAnimation(true)` in each direction is not judged, so that the panel starts at height 0 on every machine.
- `judgePanel` waits with `pumpUntil` (P19), never with a fixed sleep. The reversal starts when a height between the ends has been read.
- With no `timedPanels` every check list is as it was, so the other plugins keep their results (FR-030).

### 3.11 Iterum

Files as in P19 3.14: `src/controller/presentation_schema.{h,cpp}`, `presentation_parameter_texts.h`, `src/ui/presentation_adapter.{h,cpp}`; the guarded block in `controller.{h,cpp}` (attach in `didOpen`, :849; detach in `willClose`, :1048); CMake for `iterum_core` (`CMakeLists.txt:22`).

- **Mode** is one `control` on the `IconSegmentButton`; related parameter Mode. No tab (DS12).
- **Ten mode panels** in one `UIViewSwitchContainer` (`resources/editor.uidesc:704-706`): ten rebuilt templates, `ByParameter` (P19). Each is a region `mode.<name>` with its controls below; one `shownWhile` entry per region.
- **Hidden groups**, each a region with its own entry (`controller.cpp:880-955`): Digital Age (by Era); MultiTap note value (by Timing Pattern), snap, custom length and reset (Custom pattern), copy pattern (not Custom); the four freeze pattern groups (by Freeze Pattern Type).
- `TapPatternEditor` is one region: 32 parameters in one view, so no `relatedParameters`; its text names the two families (X7).
- One frame popup, `preset_browser`. Header and footer controls: zoom, update, save and presets as in P19.
- The editor has one active-editor pointer; two windows are handled as the shared rules ask, by the frame that the adapter gets.

### 3.12 Disrumpo

Files as for Iterum; core `disrumpo_core` (`CMakeLists.txt:20`); attach in `didOpen` (:1125) after the four animation controllers exist (:1165-1175), detach at the start of `willClose` (:1387).

**Elements**, estimated:

| Part | Elements |
|---|---|
| Header, spectrum, spectrum mode, sweep | about 25 |
| 4 band strips: group region, level meter, type menu, two tabs, main controls, one region for the Shape area | 4 × about 15 |
| 4 detail panels: panel, header, morph, node, output groups and their controls | 4 × about 27 |
| 26 type regions and their 136 bound controls in each detail panel | 4 × 162 = 648 |
| Modulation panel: sources, macros, scroll container, 32 routes with 4 controls each | about 230 |

About 1070, below the limits of 4096. The type counts were taken from `resources/editor.uidesc` (26 templates `TypeParams_*`, 136 views with a control tag). The schema test fixes the real number.

- **IDs:** `band_1` … `band_4`; `band_1.tabs.main`, `.shape`; `band_1.detail` (panel), below it `.header`, `.morph`, `.node`, `.output`, `.type_<name>`; `modulation` (panel), `modulation.routes` (scroll container), `modulation.routes.route_01` … `route_32`. The regions `band_N` and `band_N.detail.header` have no actions (C4).
- **Tabs.** `StripSegment` of the `CSegmentButton` with tag `BandNTabView`. `selectSegment` calls `Controller::setParamNormalized(switch, value)`; the container follows through VSTGUI's parameter listener (`VG/plugin-bindings/vst3editor.cpp`). No `performEdit`, so the host hears nothing.
- **Band detail panels.**
  - `panelIsExpanded(N)`: the parameter `Band N Expanded`. `panelCanMove(N, true)`: the band's container is visible. `panelMovesOverTime`: true. `panelArea`: 690 x 290 at the place that `positionContainerForBand` gives.
  - `movePanel`: `setParamNormalized` on the controller. The `AnimatedExpandController` hears it as a dependent and moves the view. It is not changed.
  - On a band that is not shown `Band N Expanded` is not touched, so nothing opens later by itself (SC-014).
- **Animation seam** (FR-035), inside `#if KRATE_PRESENTATION_API` in `controller.{h,cpp}`:

```cpp
/// Tests only: animation of the four band panels in the open editor, whatever Windows asks for.
void setPanelAnimationForTest(bool enabled);     // calls AnimatedExpandController::setAnimationsEnabled on each
```

- **Modulation panel.** `panelCanMove` true; `editorHeightWith` 830 and 600 (`kBaseHeight` and `kModPanelHeight`), whatever the window's width; `movePanel` sets `Mod Panel Visible`; `ModPanelToggleController` shows the container and asks for the resize. In the demo host the frame allows it; without a plug frame the request ends as `panel_not_moved`.
- **Scroll container:** the `CScrollView` in the panel (`editor.uidesc:774`), 198 units visible of 576. P19's `scroll_to` serves it.
- **Selected node.** Drive, Mix, Bias and the type controls are bound to `Displayed …` parameters through sub-controllers. Each names the four node parameters in `relatedParameters` (limit 16) and says "of the selected node" in its text. `parametersShownBy` in the test maps each `Displayed` ID to those four.
- **Short list with reasons:** the hidden 1 x 1 sliders and 0 x 0 displays that carry tags; the single controls of the Shape area ("the detail panel has the same controls"); the node selector of the Shape area, which hides itself with one node.
- **Conditions:** bands 2 to 4 by Band Count; the 104 type regions by the selector (Selected Node, then the type of node A to D).
- **`coveredElements`:** written from the output of the cover test (SC-018), not by eye. The test prints the union as JSON when it fails, so the sidecar can be corrected in one step. The two fixed lists of C4 stand in the test, not in the sidecar, so a run cannot adjust them by itself.

### 3.13 Parameter numbers

Read on 2026-12-27 through `krate_demo_host.exe` from the bundles in `build/windows-x64-release` (1.2.3, built 2026-12-17), in a session folder made by the application's own function, without an editor; both processes ended with exit 0 and left no file. The parameter registration of both plugins has no
later commit. **SC-020 checks these numbers.** The first task of each slice reads them again from today's code with the cases `<P>_ParameterNumbers` and `<P>_WriteParameterList` on `TH/parameter_list.h` (P19); on a difference it returns `blocked`.

| | Iterum | Disrumpo |
|---|---|---|
| Registered | 180 | 672 |
| Hidden | 1 (`MultiTap Tempo`, 915) | 4 (`Latency`, `Sweep Detected CC`, `Sweep MIDI Learn`, `Sweep MIDI CC`) |
| Visible, not automatable | 0 | 72 |
| `notOffered` | 0 | **71**: 9 view switches, 60 mirrors, 2 `needs_device` |
| **Mapped in total** | **179** | **597** |
| single entries | 138 | 48 |
| families | 5 | 51 |
| instances | 41 | 549 |
| Metadata pages | 0 | 8 |
| Presets | 101 | 120 |
| Tail as reported after loading | infinite | 0; it changes with the settings |

- **Iterum's families:** Tape Head enable, level and pan (3 each), Custom Time and Custom Level (16 each).
- **Disrumpo's families:** 13 per band (gain, pan, solo, bypass, mute, morph X and Y, mode, active nodes, smoothing, X and Y link, selected node) × 4; 20 per node (type, drive, mix, tone, bias, folds, bit depth, position X, Y and line, 10 shape slots) × 16; 4 per route × 32; 4 per macro × 4; 7 per LFO × 2;
  2 per curve point × 8; crossover × 3.
- **The 72nd** is `Spectrum Mode` (3845), a normal parameter (FR-038). `Sweep Mod Freq` (3968) is visible and read-only, and is mapped.
- The mirrors are, per band, type, drive, mix, tone, bias and ten shape slots. The two device entries are `MIDI Learn Active` (3847) and `MIDI Learn Target` (3848).
- Type, step count, unit and flags are equal within every family. Value names were not read; the generator checks them (`family_instances_differ`).
- **Titles repeat.** Iterum has two "Delay Time" and three "Feedback" of different modes. The sidecar's own names carry the mode ("Granular Delay Time"), because the author sees only those.
- Disrumpo's titles count nodes ("B1 N1 Drive") and its editor letters them (Node A). IDs and names use letters: `band_1.node_a.drive`.

**Manual sections that describe controls** (FR-039). The sidecar test requires that both columns together are exactly the `##` headings:

| Plugin | With controls | Without |
|---|---|---|
| Iterum | Interface Overview; Time, Sync, Feedback and Mix; Granular; Spectral; Shimmer; Tape; BBD; Digital; PingPong; Reverse; MultiTap; Freeze (12) | Introduction; Signal Flow; Presets; Host Automation; Tips & Tricks (5) |
| Disrumpo | Header; Spectrum and Crossovers; Bands; Distortion Types; Sweep; Modulation (6) | Introduction; Signal Flow; Interface Overview; Presets; Host Automation; Tips & Tricks (6) |

### 3.14 Sidecars, examples, smoke files

- `plugins/<p>/demo/metadata.json` by hand from the sources of FR-039, `presetRoot` `../resources/presets`. Instance lists may be filled in by a scratch script from the written parameter list.
- **Example set** from the committed catalog, so after lane M20 has written the snapshot: `action-<type>[-<action>].json` and `walkthrough.json`. Only an entry state can show `modulation`; no example moves it.
- **Smoke files.** Also written after the snapshot, and before the null test of lane M20, which plays them (section 10). The preset stands in the segment's entry (C9). All sound comes from the input, which plays from 0. No smoke file opens a preset browser, as in P19 3.15.
  - Iterum, one segment of about 25 s: a Tape or Digital preset, a feedback change, Mode by `set_parameter`, a highlight in the new mode, 8 s for the echoes.
  - Disrumpo, two segments of about 15 s: (1) `expand` of `band_1.detail`, a wait of at least 800 ms, highlight on the drive of the selected node, change of `band_1.node_a.drive`, the highlight cleared, `collapse`; (2) the type of a node changed with the spectrum visible. The preset is one with Band Count of at least 1 and Selected Node A.
- `EV/mod-panel-take.json`: `modulation` expanded in the entry state, `scroll_to` route 1, highlight, input; project with `videoSize` 1000 x 830.
- `EV/projects/<p>/run-configuration.json`: 48000 Hz, 256 samples, stereo, the editor's size, the seed `Krate Audio/<P>/update_state.json` with `sessionStartKeys`.
- `EV/projects/<p>/lane-data.json` version 1 is P19's format; `prepareParameters` stays empty.

### 3.15 Evidence scripts (`EV/`)

| File | Use | Model |
|---|---|---|
| `lane-common.mjs` | shared helpers; `SCRATCH_20 = F:/tmp/krate-demo-phase20`; refuses when an install switch is on | `P19/lane-common.mjs` |
| `make-input.mjs` | writes the lanes' input: 12 s, stereo, 48 kHz, drum hits every 500 ms and a chord, from a fixed seed; peak -6 dBFS | new |
| `test-profile.mjs`, `off-tree.mjs`, `source-off.test.mjs`, `unchanged-outputs.mjs` | profiles of nine plugins; OFF tree and fingerprints; SC-021; SC-009 | P19 |
| `lane-b20.mjs <data>` | bundles ON and OFF, warnings, presence check, pluginval, listings | `P19/lane-b19.mjs` |
| `lane-m20.mjs <data>`, `--snapshot`, `--null` | snapshot, presets with input, notes only; the snapshot alone; the null test and its two controls | `P19/lane-m19.mjs`; null depth from `specs/krate-demo-phase5/evidence/lane-p5-profundum.mjs` |
| `lane-r20.mjs <data>`, `--mod-panel`, `--judge` | recordings, then the judgement | `P19/lane-r19.mjs` |
| `lane-s20.mjs`, `lane-a20.mjs` | screenshots; ASan | P19 |
| `check-phase20.mjs` | SC-029 | `P19/check-phase19.mjs` |
| `guide.test.mjs`, `phase20-data.test.mjs` | the guide's names; run configurations, lane data, README hashes | P19 |

Exit codes: 0 pass, 1 a failed check or an open judgement, 2 a failed precondition with nothing started.

---

## 4. Contracts

### 4.1 Changed schemas

All stay closed objects. New members are optional, so no version changes (P18 DS4). `panelSettleTimes` and `settleMs` come only with group S6b, after A1.

| Schema | Version, checked where | Change |
|---|---|---|
| `contracts/audio-input/audio-input.schema.json` | **1, new**; `src/input/record.ts`, before the schema | 3.1. `source.fileName` must not hold `/`, `\` or `:`. Used by the records of a project and by `authoring/examples/example-input.json` (3.6) |
| `contracts/demo-file/demo-file.schema.json` | 1 and 2 (P23); `src/validator/gate.ts` | `$defs.playInput` in the action list |
| `contracts/plugin-metadata/sidecar.schema.json` | 1; `src/metadata/sidecar.ts` | `needsAudioInput`, `notOffered`, `resizesEditor`, `panelSettleTimes`, selector |
| `contracts/plugin-metadata/{plugin-metadata,authoring-view}.schema.json` | 1; `src/metadata/snapshot.ts` | authoring view: `kind`, `needsAudioInput`, `resizesEditor`, `panelSettleTimes`, selector. Adapter view: `notOffered` |
| `contracts/catalog/catalog.schema.json` | 1; the catalog's schema check | `kind`, `needsAudioInput`, `audioInputs`; on an element the selector, `resizesEditor`, `settleMs`; the action type `play_input` |
| `contracts/project/project.schema.json` | 1; `src/project/manifest.ts` | the kind `audio-input` |
| `contracts/execution/execution-log.schema.json` | 1; `src/engine/execution-log.ts` | `audioInput` of an action |
| `contracts/host-protocol/{plugin-load,process-configure,schedule-upload}.schema.json` | protocol 1; `host.ready` | below. `host-protocol.lock.json` stays equal: no new method |
| Presentation API wire | 1.0; `negotiate_presentation_version` | none. PD20's text changes (4.2) |

**`play_input`:**

```json
"playInput": {
  "type": "object", "additionalProperties": false, "required": ["type", "inputId"],
  "properties": {
    "type": { "const": "play_input" },
    "inputId": { "type": "string", "pattern": "^input\\.[a-z][a-z0-9_]*$", "maxLength": 64 },
    "durationMs": { "type": "integer" },
    "sourceStartMs": { "type": "integer", "minimum": 0, "maximum": 120000 },
    "levelDb": { "type": "number", "minimum": -60, "maximum": 0 }
  }
}
```

`durationMs` has no limits in the schema, so that a wrong one gives `duration_out_of_limits` (FR-007), as for other durations.

**Host protocol:**

```json
// plugin.load, response: each bus
{ "name": "Audio Input", "channels": 2, "type": "main" }
// process.configure, request and response
{ "sampleRate": 48000, "audioInputs": [{ "name": "drum_loop", "path": "F:\\...\\inputs\\drum_loop.wav" }] }
{ "sampleRate": 48000, "...": "...", "audioInputs": [{ "name": "drum_loop", "frames": 576000 }] }
// schedule.upload: a new entry
{ "sample": 96000, "kind": "audioInput", "input": "drum_loop", "firstFrame": 0, "frames": 384000, "gain": 1 }
```

`audioInputs` has at most 16 entries. A configure without the member plays no input, also when the one before had some. No notification is added.

### 4.2 Texts that move with the schemas, in the same step

Two existing tests make this more than a wish. `format-doc.test.ts:364-368` lists every path of the demo-file schema that `FORMAT.md` does not document. `authoring-doc.test.ts` does the same for the catalog schema, the authoring view's members included, and `AUTHORING.md`. A schema that moves alone turns `npm test` red.
So each row is one task of 8.6, and the text is in that task.

| Group | What changes | Texts and tests in the same task |
|---|---|---|
| S3 | the command `import-input` | `GUIDE.md`, the step before the pack is exported; `guide-doc.test.ts` (steps and commands) |
| S4b | authoring view, snapshot and catalog: `kind`, `needsAudioInput`, `audioInputs`, the selector, `resizesEditor` | `AUTHORING.md`, "Reading catalog.json" and "Reading the elements"; `FORMAT.md`, "presentation": selector and resize mark; `authoring-doc.test.ts` |
| S5a | `$defs.playInput`, the action type in `ACTION_KINDS` and in the catalog's enum, the six input rules, the changed rules | `FORMAT.md`: section "play_input" with an example, field reference, timeline chapter, rule and limits tables, "sound" for "note"; `AUTHORING.md`: planning an effect; `format-doc.test.ts`; the examples in `FORMAT.md` and all committed ones; the pinned reports in `tests/fixtures/` |
| S5b | `panel_resizes_editor` | `FORMAT.md`, rule table; the pinned reports |
| S5c | FR-054 | `FORMAT.md`, timeline chapter: where time may be added; `AUTHORING.md`: leave audio after a play |
| S6b | settle times (C1) | `FORMAT.md` and `AUTHORING.md`: wait at least `settleMs` after a panel with that number |
| S7 | timed panels, partly covered elements, resizing, PD20 | the guide `specs/krate-demo/contracts/presentation-implementers-guide.md` (:382-386, §9); `presentation-api.md` PD20 (:565-573) and the checklist rows that shared tests prove; `FORMAT.md` and `AUTHORING.md`: clear a highlight before a panel covers it (C2); `EV/guide.test.mjs` |
| D | Disrumpo's own tests | the checklist rows that name them |

---

## 5. Error model

| Layer | Form | New |
|---|---|---|
| `import-input` | a named refusal on stderr, exit 1; usage 2; lock 6; nothing written | the table of 3.1 |
| Validator | a finding with rule, JSON pointer, allowed values, hint | seven rules (3.3, 3.5) |
| Metadata generator | a refusal by name, no snapshot | `bus_type_missing` and the table of 3.5 |
| `run`, before a host | `input_not_current` | the WAV is not the one that was validated; names the input and the command |
| Host | `process.configure`: `invalid_configuration` (-32020). `schedule.upload`, and `process.start` for a queued play: `InvalidParams` (-32602). All with the path and `data.reason` | tables of 3.7. In a valid run they never appear; when one does, the attempt fails as an internal error of the application |
| Plugin | the contract's errors | `element_not_shown` for a refused move and for elements that a panel cuts apart; `operation_cancelled`, with `superseded` for a reversal and without it for a cancel; `operation_timeout`; `editor_closed`. `panel_shape_not_served` is never sent again. The word stays in the contract's list of reasons, marked as unused |
| Take | `audio_invalid` | names the span of a play |
| Host crash or hang during a play | as in Phase 5 | the retry configures the inputs and starts the play again |

---

## 6. Dependencies

No new package, tool or SDK class. Versions as in the tree.

| Dependency | Version | Used for | Verified against |
|---|---|---|---|
| Node | `^24.12.0` | everything in TypeScript; stdlib only in new modules (`node:crypto`, `node:fs`, `node:path`) | `package.json` |
| ajv | 8.20.0 | the new schema, through the existing `schemas` code | `package.json`, existing use |
| typescript, vitest, eslint | 6.0.3, 5.1.2, 10.17.0 | build and tests | `package.json` |
| FFmpeg | 9.1 | decode. Options as today: `-nostdin`, `-v`, `-xerror`, `-protocol_whitelist`, `-f`, `-i`, `-map`, `-ar`, `-c:a`. Only the value of `-ar` varies | https://ffmpeg.org/ffmpeg.html, read 2026-12-27: `-ar` "Set the audio sampling frequency." (5.7), `-xerror` "Stop and exit on error" (5.11), `-nostdin`, `-map`; https://ffmpeg.org/ffmpeg-protocols.html (`protocol_whitelist`) |
| ffprobe | 9.1 | container, codec, channels; options as today | https://ffmpeg.org/ffprobe.html (`-show_entries`, `-select_streams`, `-output_format`) |
| VST3 SDK | vendored | `BusInfo::busType`, `kMain`, `kAux`; `silenceFlags`; `kNoTail`, `kInfiniteTail` | `VST/ivstcomponent.h:82-85`, :102; `VST/ivstaudioprocessor.h:208`, :160, :168 |
| VSTGUI | vendored | `ViewSizeAnimation` (read only through the live view), `CScrollView`, `UIViewSwitchContainer` | `VG/lib/animation/animations.h:38`, `animations.cpp:67-79`; `VG/plugin-bindings/vst3editor.cpp:628-637` |
| nlohmann_json | as fetched by the host's build | parsing the new members | existing use in `host/src/` |

A small WAV reader in the host instead of `dr_wav` (`extern/dr_libs/`): the host takes one format that this application writes itself, and must judge every size before it allocates. That is less code than wrapping a general reader.

---

## 7. Test plan

**ORCH** = `npm test`, `npm run test:contracts`, `tsc`, ESLint. **NATIVE** = Catch2 programs in the ON tree through `node tools/run-gate.js --share 4` in the seeded profile. **EVID** = `node --test EV/*.test.mjs` and checks. **TOOLING** = the lints. Others are lanes of section 10.

No new C++ test program is made. `krate_demo_host_tests`, `shared_tests`, `krate_demo_fixture_tests`, `plugin_tests` and `disrumpo_tests` exist with their own `main()`.

### 7.1 Success criteria

| SC | Test | Assertion | Lane |
|---|---|---|---|
| 001 | (a) `host/tests/input_test.cpp`: `KrateDemoHost_InputTwoRunsNull` `[host][input]`. (b), (c) `lane-m20.mjs --null` | `nullDepthDb` ≤ -80 for all pairs of block sizes 32, 256, 4096; one sample later and no input: > -80 | NATIVE; M20 `--null` |
| 002 | `input_test.cpp`: `KrateDemoHost_InputSampleAccurate`, `_InputChannels`, `_InputFades`, `_InputWavLayouts` | a double that copies input to output; expected samples made by the test; null ≤ -120 dB; first and last frame of a whole file equal. `_InputWavLayouts` accepts a file in exactly the 58-byte layout of `floatWavHeader` with `fact`, one with an extensible `fmt `, and one with an unknown chunk before `data`, and gets the same samples from all three | NATIVE |
| 003 | `alloc_test.cpp`: `KrateDemoHost_InputAllocatesNothing`; `host-source-rules.test.mjs` | 0 allocations in 1000 blocks with plays that touch, fade and are panicked; `input_source.cpp`'s player part in `AUDIO_LOOP_FILES`; a planted lock is found | NATIVE, ORCH |
| 004 | `input_test.cpp`: `_InputConfigureRefusals`, `_InputUploadRefusals`, `_InputQueuedThenReconfigured`, `_InputPanic`, `_InputStop`, `_InputClearThenPanic`, `_InputSidechainOnly`; `load_test.cpp`: `_InstrumentSetupCallsUnchanged` | the reason per case, a relative path included, no block processed; the input that the double saw is the faded one and exactly 0 after 5 ms; 16 accepted, 17 refused; `setupCalls` equal the list of the phase base. **Queued:** configure with set A, upload a play, configure again, start. Without inputs, with other names, with a shorter file and at another rate: the start is refused with the reason. With a set that holds the same name and range: it runs and plays the new file's samples | NATIVE |
| 005 | `contracts/audio-input/audio-input-contract.test.mjs`, the other folders' tests; `contract-globs.test.ts` | valid and invalid fixtures, one per malformed form, also for `authoring/examples/example-input.json` with a wrong `schemaVersion`; every committed file validates; both lock files unchanged; the test output names the folder | ORCH |
| 006 | (a) `tests/unit/import-input-cli.test.ts`, `input-measure.test.ts`, `input-record.test.ts`. (b) `tests/narration-real/import-input-real.test.ts` | (a) the cases of the SC, a NaN file and a silent file with their own names; a listing with hashes before and after each refusal. (b) length within 1 ms | ORCH; (b) `npm run test:narration`, opt-in |
| 007 | `tests/unit/input-staleness.test.ts`, `input-binding.test.ts`, `engine-run-failures.test.ts` | exactly the playing segment is stale; `input_not_current`, and the scripted launcher was not called. **Binding:** a replaced played input makes the validation report stale, an unplayed one does not; a replay artifact is not recorded under the stale report; an import between stage 1 and the lock (a fake `takeLock` that replaces WAV **and** record) ends as `input_not_current` before any host; the same between two attempts; `recordValidation` answers `audio_input_changed` | ORCH |
| 008 | `tests/fixtures/demo-files/rules/<rule>/`; `tests/unit/semantic-input.test.ts`, `timeline-input.test.ts` (below), `quality.test.ts`, `presentation-resize.test.ts` | each refusing fixture gives exactly its finding; the compiled configure of 16 inputs passes the host schema | ORCH |
| 009 | `EV/unchanged-outputs.mjs` | byte equality for nine reference sets after the listed texts | EVID |
| 010 | `format-doc.test.ts`, `authoring-doc.test.ts`, `guide-doc.test.ts`, `authoring-pack-<p>.test.ts` | names come from the catalog schema; each file is green at the end of every group of 8.6, not only at the end (4.2); packs of nine plugins (eight without Vorago's presentation part: its catalog has no elements) | ORCH |
| 011 | `metadata-kind.test.ts`, `metadata-not-offered.test.ts`, `metadata-selector.test.ts`, `authoring-catalog.test.ts`, `export-pack-cli.test.ts` | one case per refusal; the selector's table | ORCH |
| 012 | `engine-input.test.ts`, `capture-verify.test.ts`, `engine-cleanup.test.ts` | the upload of each case; the spans, for a finite, a zero and an infinite tail; the order of an abort | ORCH |
| 013 | `plugins/shared/tests/test_presentation_helper_timed_panels.cpp` (new), `test_presentation_helper_panels.cpp`; negatives | the list "Cases of SC-013" below, on `presentation_helper_editor` in a never shown window; each planted defect gives its own finding only | NATIVE |
| 014 | `plugins/disrumpo/tests/unit/presentation/presentation_band_panels_test.cpp`: `Disrumpo_PresentationBandPanels` `[disrumpo][presentation]` | the five parts of the SC; the heights that were seen are printed | NATIVE |
| 015 | `presentation_conformance_test.cpp`: `<P>_PresentationConformance` | 0 findings; the timed and scroll checks are in the list of run checks | NATIVE |
| 016 | `node tools/lint-plugin-presentation.js`, `--self-test` | baseline `[]`, or recorded NOT MET | TOOLING |
| 017 | `presentation_schema_test.cpp`, `presentation_views_test.cpp` | equal to the listing; every row bound in some state | NATIVE |
| 018 | `presentation_conditions_test.cpp`: `<P>_PresentationConditions`; Disrumpo's covers `Disrumpo_PresentationCovers` | reads `demo/metadata.json`; 0 differences in both directions. The excluded IDs are printed and equal the fixed list of twelve; the listed elements with an untouched child are printed and equal the fixed list of eight sliders (C4) | NATIVE; the covers may take the tag `[long]` only when measured above 15 s, else they are split by panel |
| 019 | `Disrumpo_PresentationScrollTo` | the route's rectangle inside the visible part | NATIVE |
| 020 | `metadata-<p>-sidecar.test.ts`, `authoring-examples-<p>.test.ts` | the numbers of 3.13; the items of FR-044 in the compiled walkthrough. **FR-012:** both sidecars have `needsAudioInput === true`; both committed snapshots, and the catalogs made from them, have `kind: 'effect'` and `needsAudioInput: true` | ORCH |
| 021 | named cases in both trees; `EV/off-tree.mjs`; `EV/source-off.test.mjs` | as the SC says | NATIVE, EVID |
| 022 | `lane-m20.mjs`, then `--null`; `tests/host-real/metadata-<p>.test.ts` | as the SC says. The notes-only take must agree with the sidecar: no audible window exactly when `needsAudioInput` is true. **Both records are needed** | M20 |
| 023 | `lane-r20.mjs` | as the SC says | R20 |
| 024, 025, 026 | `lane-b20.mjs`, `lane-s20.mjs`, `lane-a20.mjs` | as the SC says; A20 runs `Disrumpo_PresentationCloseDuringMove` (200 times) and `KrateDemoHost_InputQueuedThenReconfigured` | B20, S20, A20 |
| 027 | `check-build-warnings.js`, clang-tidy, the eleven lints | exit 0, no baseline grows | TOOLING |
| 028 | `tests/unit/no-coordinates.test.ts` | no new exception | ORCH |
| 029 | `EV/check-phase20.mjs` and its test | as the SC says; roadmap `:2020`, `:2044` by content; `spec.md` holds A1 to A3; for each plugin a passing record of lane M20 **and** of its `--null` part, whose demo-file and snapshot hashes are those of the committed files | EVID |
| 030 | CI | `demo-ci.yml`: `native-plugins-windows` (iterum, disrumpo), `native-windows`, `orchestrator-windows`; `ci.yml`: `build-windows` | PENDING-CI |
| 031 | the `[presentation]` cases of the nine other programs | 0 failures; listings byte-equal | NATIVE |
| 032 | `presentation_mod_panel_test.cpp`: `Disrumpo_PresentationModPanel` | sizes, overlays at 100 and 200 %, 0 edits, equal state. In addition at 125 % and at a design width of 1100: `expand` and `collapse` are `completed`, the height is within 1 unit of 830 and 600, the width stays | NATIVE |
| 033 | `tests/unit/compare-snapshot.test.ts`; `metadata-fixture.test.ts` | the cases of the SC | ORCH; host-real in the ON tree |
| 034 | `tests/unit/input-holds.test.ts`, `engine-apply-holds.test.ts`, `engine-segment-holds.test.ts` | the table of the SC; the plan's sum per play ≤ audio left | ORCH |
| FR-056 (A1) | `settle-times.test.ts`, `metadata-settle-times.test.ts`, `engine-settle-times.test.ts`; the doc tests | 300 and 5001 refused, 301 and 5000 accepted; after an `expand` with 800 ms a wait of 799 ms is `settle_too_short`, 800 is not; the panel's action completes at 600 ms and fails at 801; `settle_time_not_a_panel`; the same results as before without the member. Its parts belong to SC-005, 008, 010, 011 and 012 once A1 is in the spec | ORCH |

**Cases of `timeline-input.test.ts`** (FR-007)

- `segment_not_ended`: a play whose end plus release is 1 ms past the segment's end is refused, one that ends exactly on it is accepted. Each for a finite tail, a tail of 0, an infinite tail and no plugin facts, and each with and without `durationMs`.
- `duration_out_of_limits`: 99 and 120001 refused, 100 and 120000 accepted.
- `schema_violation`: `levelDb` -60.1 and 0.1, `sourceStartMs` -1 and 120001.
- A play that runs across a `load_preset` gives the same findings as a held note at the same times, which is none; a play that starts 299 ms after the `load_preset` gives `settle_too_short`, as the note does.

**Cases of SC-013.** Made-up panels that take 250 ms; the provider's own times run on the injected clock.

| From | Cases |
|---|---|
| FR-026, completion | `expand` and `collapse` are `pending` at every poll before the live rectangle is final and `completed` at the first drain after it, also when the adapter's flag changes at the start |
| FR-026, overlays and waiting requests | Highlight, tooltip and menu on what the move hides or covers are gone when `movePanel` is called (the adapter notes the order). No element inside or under the moving panel is highlighted. A request for one inside and for one below waits, then runs with the time that is left; a third whose time is over before the arrival ends with `operation_timeout` |
| FR-026, no move needed | A panel that is there already, and a plugin that arrives inside the call: `completed` at once |
| FR-026, reversal | Both directions: the first `cancelled` with `superseded`, never `completed`, although the view stands at its end position for one tick; the second `completed` at its own end |
| FR-026, a person's click | The same result for the operation; one state event, at the arrival |
| FR-026, timeout and closed editor | `operation_timeout`, the panel arrives later with one state event; `editor_closed`, no pending entry left |
| FR-026, refused move | `panelCanMove` false: `element_not_shown`, 0 calls of `movePanel`, the adapter's flag unchanged |
| 3.9, the other rows | Cancel, alone and with a second operation for the same arrival; the same request twice; `set_presentation_state` with three changes, also cancelled after the first; `reset_presentation_state` with two panels; the state after opening |
| FR-027 | A covered corner and a covered middle: `highlight`, `show_tooltip` and `open` answer `element_not_shown`, and the panel moves. **The assertion that decides A2:** highlight set, panel opens, nothing is drawn; panel closes, `checkHighlight(true, element)`: it is drawn again |
| FR-028 | A panel with `editorHeightWith`, at 100 and 200 % zoom: after each move a highlight outside and one inside the panel lie on the rectangles of their views, and all rectangles are read again. At 125 % the move completes. An editor that refuses the size: `panel_not_moved` |

`MadeUpEditor` is a `CFrame` and no `IPlugView` (`plugins/shared/tests/presentation_helper_editor.h:74`), so `StubPlugFrame` cannot resize it. It gains a resize of its own that does what `requestResize` and a host do: `frameWindowSize`, rounded down, then the frame's new size, or a refusal. SC-032 uses the real
`VST3Editor` with `StubPlugFrame`.

Notes for the cases with real time: SC-013, 014 and 032 run VSTGUI's own animation with `pumpUntil`. They assert states and sizes and no duration, so they carry no `[wallclock]` tag. Host cases use `unpaced` pacing.

### 7.2 Functional requirements without a row of their own

| FR | Proof |
|---|---|
| 009 | SC-010; `limits-schema.test.ts` |
| 027 | SC-013, and the changed cases of 7.3 |
| 030, 048 | SC-031; `lint-demo-plugin-names.js` |
| 036, 040, 042 | SC-019; SC-018 (`Disrumpo_PresentationCovers`); SC-020 and SC-022 |
| 046, 047, 050 | SC-021, SC-024, SC-025; SC-024; SC-030 |
| 055 | SC-006, SC-008, SC-011 |
| 035 (seam) | the option-OFF source check of SC-021 shows that it is not there |
| 041, 049, 051 to 053 | SC-029 |
| 043 (pack size) | `authoring-pack-<p>.test.ts` prints the sizes; `compliance.md` holds them |
| 045 | SC-029, `EV/guide.test.mjs` |
| 012 | SC-020 (the values), SC-011 (the refusal), SC-022 (the notes-only take) |
| 025 | SC-007 (`input-binding.test.ts`) |
| 056 (A1) | its row in 7.1, and the recording of SC-023 |

### 7.3 Edits of existing tests, listed in `EV/test-edits.md`

- `test_presentation_helper_panels.cpp:820-847`: `panel_shape_not_served` becomes `element_not_shown`, and the panel moves (FR-027, the only changed assertions). :618-641 and Seraphis's `presentation_panel_test.cpp:475`, :480 (`panel_not_moved`) stay.
- `tests/unit/interfaces.test.ts`: types that got members. `limits-schema.test.ts`, `catalog-complete.test.ts`: more members. `authoring-catalog.test.ts:92-101`, `validator-registry.test.ts`, `validator-tables.test.ts`: one more action type. `format-doc.test.ts`: more rules than 58.
- `host-source-rules.test.mjs`: the new file in the list.
- `metadata-*.test.ts`: the shared comparison.
- `schedule_test.cpp`, `load_test.cpp`: only added cases.

### 7.4 Tests of the evidence scripts

Each script has a `.test.mjs` on made-up records: a missing record is exit 2, a planted miss exit 1. `make-input.test.mjs` checks length, peak and that two runs agree within 1e-6 per sample. `lane-r20.test.mjs` proves exit 2 when animations are off, with the reading replaced. `lane-m20.test.mjs` proves that `--null`
exits 2 without a passing M20 record or without the smoke file, and exits 1 without any upload when `validateDemo` refuses the file.

---

## 8. Build integration

### 8.1 `package.json`

`test:contracts` (:13) gains `contracts/audio-input/*.test.mjs`. So do the step "contract tests" of `demo-ci.yml` (:106-114, list and texts) and `tools/hooks/guard-ci-gates.js:126-139` (C6). No new script.

### 8.2 CMake

- `host/CMakeLists.txt`: `src/input_source.cpp` in `krate_demo_host_core`; version 0.5.0. `host/tests/CMakeLists.txt`: `input_test.cpp`.
- `plugins/shared/tests/CMakeLists.txt`, in the `KRATE_PRESENTATION_API` block: `test_presentation_helper_timed_panels.cpp`. The helper gets no new source file.
- `plugins/{iterum,disrumpo}/CMakeLists.txt`: `if(KRATE_PRESENTATION_API)` with `target_sources(<p>_core PRIVATE ...)` and `target_link_libraries(<p>_core PUBLIC krate_presentation_helper)`.
- Their `tests/CMakeLists.txt`: the presentation sources, `TH/presentation_test_window.cpp`, the test data folder, inside the same `if`, before `krate_test_pch` and `krate_test_unity`, as in `plugins/seraphis/tests/CMakeLists.txt:193-222`. For Iterum only `plugin_tests`; `approval_tests` is not touched.
- **ON tree** `build/krate-demo-probes`, configured only when it is missing or has the option OFF:

```
"/c/Program Files/CMake/bin/cmake.exe" -S . -B build/krate-demo-probes -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DSMTG_CXX_STANDARD=20 -DVSTWORK_BUILD_TESTS=ON -DVSTWORK_BUILD_KRATE_DEMO_PROBES=ON -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF -DGIT_EXECUTABLE="C:/Program Files/Git/cmd/git.exe"
```

- **OFF tree** `build/krate-demo-off20`: the same with `-DKRATE_PRESENTATION_API=OFF`.
- Agents build test programs, the host and the fixture with `-m:2`, never a bundle target of a plugin. The fixture is not installed anywhere.

### 8.3 clang-tidy

Targets exist in both scripts: `shared`, `iterum`, `disrumpo`, and `krate-demo` for the host. The scan roots of `tools/affected-tests.js:49` and `tools/tidy-changed-files.js:40` have `apps/krate-demo` already; nothing is added. Runs: `./tools/run-clang-tidy.ps1 -Target <t> -BuildDir build/windows-ninja -Jobs 4`, on
changed files only. The database must have the option ON; the task checks that the new files are in it.

### 8.4 CI: `.github/workflows/demo-ci.yml`

- Job `native-plugins-windows` (P19) gains two legs:

```yaml
          - { plugin: iterum,   bundle: Iterum,   tests: "plugin_tests approval_tests", variable: KRATE_DEMO_ITERUM_VST3 }
          - { plugin: disrumpo, bundle: Disrumpo, tests: "disrumpo_tests",              variable: KRATE_DEMO_DISRUMPO_VST3 }
```

- `tests` is a new matrix member; the older legs get `<plugin>_tests`. The presentation gate runs with the filter of P19. Iterum's leg has one more command, `run-gate.js --scope all` for `approval_tests` with the per-push exclusions and its `# gate-all-ok:` reason, because its cases carry none of the four tags.
- The profile step seeds the leg's own plugin; `test-profile.mjs` seeds nine.
- `orchestrator-windows` finds the new vitest files by its globs; the contract list is edited (8.1).
- Nothing is pushed. **PENDING-CI:** SC-030.

### 8.5 `.gitattributes`

`specs/krate-demo-phase20/evidence/projects/** -text` with a comment line, as for the earlier phases (:64, :66).

### 8.6 Order of work

One heavy job at a time: `-m:2`, `--share 4`, `-Jobs 4`. Tasks inside one row touch different files unless "one after another" is said.

| Group | Work | Gate |
|---|---|---|
| **S0** | `base-check.md` (Phases 25, 22, 23, 19; Iterum's base version; which of A1 to A3 `spec.md` holds), phase base, `exceptions.md`, `lane-common.mjs`, `test-profile.mjs`, `off-tree.mjs` | EVID |
| **S1** | Contracts that no author reads, with fixtures and TypeScript types, in one task: audio-input, execution log, host protocol, the host adapter's types; the three glob lists. **Not here:** the demo file (S5a), the authoring view and the catalog (S4b), the project kind (S3) | ORCH |
| **S2** | Host: bus types and activation; then loader; then player, schedule entry, the check of queued plays and stop. One after another | NATIVE: `krate_demo_host_tests` |
| **S3** | Import, one after another: decode with a target; measure and record; the project kind with its schema; **one task** for the command and `GUIDE.md` (4.2) | ORCH |
| **S4** | (a) Generator: sidecar schema and refusals, kind from the buses, not offered, selector, resize, snapshot comparison. (b) **One task:** authoring view, snapshot and catalog with their texts (4.2). (c) The pack with the example record and the warning | ORCH |
| **S5** | (a) **One task:** `$defs.playInput`, the action type, the input rules, the changed rules, their texts and doc tests (4.2); until S6 the compiler refuses a file with a play by an internal error, so that no play is dropped silently. (b) The resize rule. (c) FR-054. (d) The binding of the verdict: hashes in `ValidatedDemo`, the rule input `played`, `recordValidation` (3.2). One after another | ORCH |
| **S6** | Adapter and engine: compile, upload, configure, comparison with the validated hashes, log, sound spans | ORCH |
| **S6b** | **Waits for A1. One task:** settle times from the sidecar to the engine, with schemas, rules and texts (3.3, 3.5, 3.8, 4.2) | ORCH |
| **S7** | **Waits for A2.** Helper: covers first, then timed panels, then resizing; the probe and its negatives. Each task changes the guide, `presentation-api.md` and the checklist rows for its own behaviour (4.2); `EV/guide.test.mjs` comes with the first. One after another | NATIVE: `shared_tests`, fixture, then SC-031; ORCH, EVID |
| **S8** | Roadmap lines; CI legs; lane scripts; `unchanged-outputs.mjs` | EVID, TOOLING |
| **S9** | Closing task of the shared part | the above, scoped |
| **I** | Iterum: (1) parameter cases, identifier review; (2) table, texts, adapter, CMake; (3) its tests, baseline entry removed; (4) sidecar and its test; (5) **`blocked` until B20 and M20 are recorded**; (6) corrections (after a change of the sidecar: `blocked` until M20 `--snapshot`), snapshot case, examples, smoke file; (7) **`blocked` until M20 `--null` is recorded** for this smoke file; (8) `blocked` until R20; (9) closing task with the OFF tree | NATIVE, ORCH, EVID, TOOLING |
| **D** | **Waits for A3 and S6b.** Disrumpo: the same nine steps, with the band panels, covers, scroll, modulation panel and the checklist rows that name them in (3), and `mod-panel-take.json` in (6) | the same |
| **Z** | `unchanged-outputs.mjs` again, `source-off.test.mjs`, `check-phase20.mjs`, `compliance.md`; the main loop runs A20 and S20 | EVID |

- S2, S3 and S7 have no files in common with each other and may be written side by side after S1; their builds are not. Tasks that change `FORMAT.md` or `AUTHORING.md` (S4b, S5a to S5c, S6b, S7) run one after another.
- I and D are independent (FR-052). Table and sidecar work of the two may be written side by side. D needs S7's timed panels, I needs only its covers. A missing A1 or A3 holds D back, not I: S9 and I may close while S6b waits, and S6b is then closed with D.
- No file of any task includes, imports or tests code of Vorago.
- A task that waits for a lane reads the record files and returns `blocked` with the list of what is missing.

---

## 9. Plugin-side changes

| Plugin | Files | `editor.uidesc` | Default look |
|---|---|---|---|
| Iterum, Disrumpo | 3.11, 3.12; `CLAUDE.md` section; `demo/metadata.json`; tests | **no change**, so no XSLT is needed | cannot change: without a highlight the overlay draws nothing; SC-025 proves it |
| Disrumpo | the ON-only animation seam in the controller | none | |
| shared | `H/` only | none | |

- Rows bind by control tag, `custom-view-name`, view class and enclosing place. Disrumpo's panels and strips are told apart by the hidden displays that carry `BandNContainer` and `BandNExpandedContainer`; the type controls by their enclosing switch container. When a view cannot be told
  apart, the task stops; a `uidesc` change is outside this phase and goes to the user.
- `AnimatedExpandController`, `ModPanelToggleController` and `NodeSelectionController` are not changed.
- Processor, parameters, state, presets, `plugin_ids.h`, `resources/`, `version.json` and `CHANGELOG.md` have an empty diff (SC-021).
- Lints that must stay green: the eleven of SC-027 (editor baseline, state paths, audio-thread allocations, allocation probe, block-rate probe, option-menu popup and the others), and `lint-plugin-presentation.js` with the shrinking baseline.

---

## 10. Lanes that need the user or the main loop

`EV/lanes.md` has an entry for each: SC, reason, what the user does first, exact command, record, pass, what to do when it is red, status. No agent runs one. One at a time, alone on the machine. `<data>` is `EV/projects/<p>/lane-data.json`.

| Lane | The user first | Script | Record |
|---|---|---|---|
| **B20** bundles, pluginval | nothing | `node EV/lane-b20.mjs <data>` | `EV/records/lane-b20-<p>/` |
| **M20** metadata, presets, notes only | nothing; no window, no sound device | `node EV/lane-m20.mjs <data>`; `--snapshot` after a sidecar change | `EV/projects/<p>/records/lane-m20/`, the snapshot and its README |
| **M20 `--null`** null test | nothing; no window, no sound device. Needs a passing M20 record and the committed smoke file | `node EV/lane-m20.mjs <data> --null` | `EV/projects/<p>/records/lane-m20-null/` |
| **R20** smoke recordings | **unlocks the desktop, turns notifications off, leaves mouse and keyboard alone.** For Disrumpo the Windows setting "Animation effects" is on; the user turns it on and back | `node EV/lane-r20.mjs <data>`, for Disrumpo also `--mod-panel`; then `--judge` | `EV/records/lane-r20-<p>/` |
| **S20** screenshots | nothing | `node EV/lane-s20.mjs` | `EV/records/lane-s20/` |
| **A20** AddressSanitizer | nothing | `node EV/lane-a20.mjs` | `EV/records/lane-a20/` |
| **CI** | opens the one pull request of the roadmap | none | `compliance.md` |

- **Order for one plugin:** B20; M20; corrections, with M20 `--snapshot` when the sidecar changed; examples and smoke file; M20 `--null`; R20. Then the other plugin. A20 and S20 at the end. M20 is two runs because the smoke file is written against the snapshot that the first one makes.
- **M20 `--null`.** The compiled smoke file is played without an editor: entry preset first, then all scheduled items at their planned times in one upload, `unpaced`, each run in a host process of its own. Presentation actions are left out. The controls are the same with the input one sample later, and without it.
  - **The normal gate holds here too.** In the lane's project (`init`, `metadata`, `import-input`, the smoke file as `demo.json`) the script calls `validateDemo` and gives the issued `ValidatedDemo` to `compile`, which takes nothing else. A file with a finding ends the lane with exit 1 before a host starts. The record has the
    hashes of the demo file, the report, the snapshot and the input, written before the first upload.
  - A changed smoke file, snapshot or host repeats it. `check-phase20.mjs` compares the hashes.
- **M20, presets.** 221 presets, each with 2 s of input and its tail, `unpaced`. When a preset gives no audible window it is named in `exceptions.md` and in its description, and the lane is run again for the snapshot. More than that is the user's decision; no bar is lowered.
- **M20 also measures** what notes alone give, for both plugins: one take with notes and no input. It is compared with the sidecar: silent exactly when `needsAudioInput` is true (spec, Review note 3). It costs one run per plugin.
- **R20, reduced motion.** Before a Disrumpo recording the script reads the setting that the plugin reads, `SPI_GETCLIENTAREAANIMATION` (`plugins/shared/src/platform/accessibility_helper.cpp:65-66`), with a small read-only query of its own (`SystemParametersInfoW`, user32) on the model of `src/capture/win32-query.ts:50-57`. Off: exit 2 with the name of the setting. The script never
  writes it.
- **R20, judge:** the frames of SC-023, chosen by the times in `lane-data.json` (`judgeFrames`). For the moving panel it takes the frames between the issue and the completion of `expand` in the execution log.
- **S20** exits 2, "NO RESULT, repeat the run", when the two OFF renders differ.
- **After a red lane:** a change under `plugins/`, `dsp/` or the host repeats B20 for what it reaches. A sidecar change repeats M20 `--snapshot`, M20 `--null` and R20 of that plugin.

---

## 11. Safety

- **Where plugins are loaded from.** Tests build controller and processor in process. Lanes and CI pass an absolute bundle path in a build tree. Never a system VST3 folder. All trees have both install switches OFF, and B20, S20 and A20 refuse otherwise.
- **Settings.** The shared test session (P19) redirects the settings folder, gives temporary preset folders and compares the seed at the end of each case. A host session gets its own `krate-demo-session-*` folder, which the host insists on. The zoom is only ever the seeded one.
- **Windows settings** are read, never written. No test reads the animation setting: it uses the seam.
- **Files.** `import-input` opens the source for reading and writes below `inputs/` and the manifest, through a temporary file and a rename. The name comes from the checked ID, so it cannot leave the folder. The host opens inputs for reading. Tests write to a temporary folder, lanes to
  `F:/tmp/krate-demo-phase20/`.
- **Untrusted sound files:** FFmpeg with a named format, `file,pipe` as the only protocols, a time limit and a limit on its output. The host checks sizes before it allocates.
- **What was validated is what is played.** The hashes of the inputs are part of the verdict (3.2), and the host judges a queued play again at the start (3.7).
- **No path leaves the machine's records.** The record holds a file name, the catalog neither name nor path, and the execution log an ID and a hash.
- **Stopping.** Abort: `schedule.clear`, then `transport.panic`: notes off, the input fades in 5 ms. `process.stop` waits for the fade. A host that does not answer is killed as in Phase 5; nothing of it can sound, because it has no audio device.
- **Never in a test:** a shown window, a native dialog, simulated input, a bundle built by an agent, pluginval, a recording, a write to a system folder, ProgramData or the user's settings.
- **No AI and no network.** Nothing here calls a model, a speech service or an MCP server. The lanes' input is made by arithmetic. `lint-demo-no-ai.js` stays green.
- **Semantic only.** An input is an ID, a route is an element, a panel is an element. The sizes of panels stay inside the plugin and its tests.

---

## 12. Risks

| # | Risk | What is done |
|---|---|---|
| K1 | Disrumpo's pack is too large for a chat: about 1070 elements, 104 selector conditions, and 21 condition values for each of 120 presets | Families and short texts from the start. The sidecar task measures the pack early. Then shorter texts; nothing is left out (FR-043) |
| K2 | A smoke schedule does not null: noise, random grains or a free-running LFO | The smoke presets are chosen for repeatable modes (Tape or Digital, no random modulation). M20 `--null` stops and the user decides; the bar stays |
| K3 | A panel takes longer than 800 ms in a recording | 800 is 2.5 times the longest measured. SC-023 records the real time; the number is one line of the sidecar |
| K4 | The case for sizes between the ends is unsteady on a busy machine: one slow poll jumps over 250 ms | The probe polls in the message loop without sleeps, up to five moves in each direction, and needs one sight. It fails when five moves show none |
| K5 | Phases 25, 22, 23 or 19 changed a function this plan names | The base check; code is found by name; `blocked` instead of a guess |
| K6 | A change in the helper alters a result of another plugin | FR-027 is taken to the letter (3.9): only the case that was refused gets a new answer. SC-031 runs the presentation cases of all other plugins with unchanged assertions; a red one stops the task |
| K7 | The 16 largest inputs need 740 MB | The host reads only the inputs of the segment. A failed allocation is caught on the UI thread and refused as `input_too_large` |
| K8 | The time budget of FR-054 meets P22's narration waits in a way that nobody planned | One pure function owns budgets; the table of SC-034 has a case for a wait of P22 inside a play |
| K9 | Two windows of Disrumpo: the controller has one set of animation controllers | The adapter belongs to one frame and reads that frame's views. The session opens one editor; the older two-window test stays green |
| K10 | Vorago has no yes: baseline `["vorago"]` | SC-016 and Phase E are recorded NOT MET (FR-051). Nothing else waits |
| K11 | The Iterum leg exceeds 60 minutes | The time is known only from CI. When it does, `approval_tests` moves to a leg of its own |
| K12 | The bundles that gave 3.13 are ten days old | The parameter cases read today's code first |
| K13 | An answer to questions 2 to 4 comes late | Each holds back only its own group (0.3); the shared part except S6b and S7, and the texts of Iterum, can go on. Iterum's table needs S7's covers |
| K14 | The two renders of a page switch do not null because the plugin's default sound is random | The probe reports it as a finding; the plugin's test then chooses a repeatable preset for `runProcessorWith`. The bar stays |

---

## 13. Plan decisions and open questions

| # | Decision | Why |
|---|---|---|
| PD1 | Settle times per panel, in the sidecar (C1) | The alternative is a take that fails by chance |
| PD2 | An element without a single free rectangle = wholly covered, highlight kept undrawn (C2) | One rule in helper and validator, no changed result elsewhere |
| PD3 | `decodeVoice` gets a target instead of a new module | The smallest change that has one place |
| PD4 | `kind` stands in the authoring view only | The catalog and the validator read it there; two copies could differ |
| PD5 | The catalog has the `play_input` row and `audioInputs` only for an effect | Old catalogs stay byte-identical (FR-008) |
| PD6 | The frames of a play do not depend on its start; two touching plays may lose one frame | A hold cannot change the range, and the host never sees an overlap |
| PD7 | A hold inside a play gets its whole time or none | The spec says so: "a point whose added time does not fit is not offered" |
| PD8 | Smoke files load their preset in the entry (C9) | It is the only place that is repeatable |
| PD9 | `panelCanMove` is asked before anything is set | FR-026: a refused move changes nothing |
| PD10 | The host reads its own WAV format with its own small reader | Section 6 |
| PD11 | Iterum is built before Disrumpo | It proves the input without panels |
| PD12 | The word `panel_shape_not_served` stays in the contract's list | Removing it would change the 1.0 text for older plugin builds |
| PD13 | A queued play is judged again at `process.start`, not refused at `process.configure` | The start is the one place that every way goes through, and it already does this for parameters |
| PD14 | The validated hash of an input is the reference, not its record | A record can be replaced together with its WAV |
| PD15 | Settle times are one task of their own (S6b) | A missing ruling holds back one task, and a "no" removes one task |
| PD16 | A page switch is judged by two renders of the real processor | "Not used by the processor" is measured and not only cited |

**Questions for the user, all answered on 2026-12-27 as the plan assumes: yes to each.** Questions 2 to 4 belong to A1 to A3 of 0.3.

1. **Vorago:** the user's own yes for its presentation interface is still missing. Without it SC-016 and the Phase E deliverable are NOT MET (spec, "Pending confirmation"). Nothing in this plan waits for it.
2. **C1 (A1):** may the sidecar and the catalog get the extra member for a panel's settle time? The spec does not name it. The plan assumes yes, and builds it only when FR-056 is in the spec. The other way is a higher limit for every plugin, which changes existing results.
3. **C2 (A2):** is it right that a highlight on a partly covered element is kept undrawn and comes back, as for a wholly covered one? The spec's DS10 and its edge-case table say it ends. The plan assumes kept. The helper is not touched before the answer.
4. **C3 and C4 (A3):** may `coveredElements` and SC-018 leave out twelve named elements? They are the four detail panels, which the check of Phase 18 refuses in the list, and the four strip regions and four header regions, which no action can name. Everything else that a panel touches is listed. The plan assumes yes.

---

## Review notes

**First challenge round, 19 issues.** All are applied; none was rejected. Where the plan differs in detail from the suggestion:

- **`spec.md` is not edited here,** because this step changes the plan only. 0.3 gives the wanted text and the group that waits for it. The task step may run before the user has answered, so the groups themselves check the spec.
- **The fixed list of SC-018 has twelve names, not eight.** Read against `editor.uidesc`, the panels of bands 2 to 4 also cut the header of band 1's detail panel apart. The headers became groups without actions. The check of the first draft, "no listed element has an untouched child", would have failed on Morph X and
  Morph Y of the Main tabs; they are now a second fixed list (C4).
- **S4 to S6 do not wait for A1.** Everything of C1 is in S6b, and only that waits, and Disrumpo with it.
- **The authoring view moved out of S1 as well.** `authoring-doc.test.ts` ties it to `AUTHORING.md` as `format-doc.test.ts` ties the demo-file schema to `FORMAT.md` (4.2).
- **The checklist rows that name Disrumpo's tests** come with those tests in D, not in S7. The others are in S7.
- **`editorSizeWith` became `editorHeightWith`.** Only the height is compared, so nothing asks for a width.
- **The made-up resizing panel does not use `StubPlugFrame`,** because the made-up editor is no `IPlugView`. It rounds as `requestResize` does; SC-032 uses the stub (7.1).
- **A tail of 0 gives no allowance.** The first draft said that notes get `releaseAllowanceMs` for it. `releaseModel` gives 0 ms (`src/validator/timeline.ts:24-32`); 3.3, 3.8 and the tests follow the code.

**Doc status:** DRAFT, after the first challenge round. Built, tested and measured so far: nothing except the parameter lists of 3.13.
