# Krate Demo Phase 14: Narration Import and Timeline Fitting. Technical plan

**Status:** DRAFT plan for the reviewed spec. No implementation yet. Windows only (user ruling 2026-12-15).
**Date:** 2026-12-25. **Base:** `feat/krate-demo` at `ed197b984`.
**Spec:** `specs/krate-demo-phase14/spec.md` (DS1-DS14, FR-001 to FR-050, SC-001 to SC-019). A plan decision (PD) that
refines the spec says so. All PDs are listed in section 12.

**THE APPLICATION CONTAINS NO AI.** Nothing here adds a model call, a speech service, an MCP server or a network call.
The voice is a file the user supplies. The only new processes are the local `ffprobe` and `ffmpeg`.

---

## 0. Reading guide and corrections to the spec

Paths are relative to `apps/krate-demo/` unless they start with `specs/`, `tools/`, `plugins/` or `.github/`. Every
`file:line` was read for this plan in the working tree at `ed197b984`. The spec was verified at `7de2bdfed`, one commit
earlier.

| Spec says | What the code shows | Effect |
|---|---|---|
| `segment.ts`: "Change only to write `narrationTiming`" (existing pieces table) | `runAttempt` resolves the segment again from `demo.json` (`src/engine/segment.ts:325`). Those times feed `cursorMs`, `sample`, `#endSampleOf`, `#statusOf` and the run events (`:1112-1153`). Without holds, every action after a hold would be logged at the wrong time | `runAttempt` must apply the segment's holds to its own resolution (section 3.3, PD1) |
| The FORMAT.md sentence is at :774-775 | It is at `authoring/FORMAT.md:771-772` | section 4.6 |
| `readLockState` at `jobs.ts:160` | `src/engine/jobs.ts:161` | reuse |
| The contract glob goes to `demo-ci.yml` :110 | The glob list is at `.github/workflows/demo-ci.yml:110`; the error text (:111) and the notice text (:113) also list the contract names | All three lines change (section 8.3) |
| SC-006 needs a loopback listener | `tools/lint-demo-no-ai.js` flags `node:net` in tests too (its self-test case "repo: node:net in tests/unit/a.test.ts", :601), and FR-046 allows no new allowance | The listener lives outside `apps/krate-demo/`, in a folder of its own (PD12) |
| `import-voice` refuses while a run lock is live and ignores a stale one (FR-007, edge cases) | One look at the lock does not keep the two commands apart. A `ProjectManager` keeps the manifest it opened (`src/project/project-manager.ts:63`) and writes it back whole (`:75`, `:79`). `run` opens the project at `src/engine/run.ts:148`, takes the lock only at `:194`, and records through the early object (`:256`) | `import-voice` holds the lock while it writes, and `run` opens the project again after taking it (PD13, PD14) |

---

## 1. Summary

New commands, in the order a user meets them:

1. `krate-demo narration-script <projectDir> --out <dir>` writes the script as text and JSON.
2. `krate-demo import-voice <projectDir> --from <dir> [--confirm-text <id>]...` converts, measures and records the voice
   files, then builds the narration track when everything is recorded.
3. `krate-demo run` lengthens a segment at safe points for a voice that is already imported (voice first).
4. `krate-demo status` names unusable voice files and segments that do not fit.

What this phase does **not** have:

- no C++, no CMake change, no native thread, no JSON-RPC method, no host protocol change;
- no plugin source, state, `process()` or `editor.uidesc` change;
- no demo-file schema change (`schemaVersion` stays 1);
- no new npm package.

The one file touched under `plugins/` is data: `plugins/profundum/demo/metadata.json`.

---

## 2. Architecture

```
narration-script ─┐
import-voice ─────┤ src/cli/narration-inputs.ts (project, valid report, demo document)
status ───────────┘        │
                           ▼
              src/narration/importer.ts  createNarrationImporter()
                 │ script.ts  import.ts ─► decode.ts ─► ffprobe / ffmpeg (child processes)
                 │ voice-asset.ts   wav-writer.ts   track.ts
                 │ holds.ts (pure)  fit.ts  readiness.ts
                 ▼
              src/project (ProjectManager)   src/engine/execution-log.ts (readExecutionLog)

run ─► src/engine/run.ts ─► deps.createNarration()      lazy import() in defaults.ts, the only value edge
                         ─► src/engine/narration-plan.ts   facts for the importer, answers for compile and the log
                         ─► src/engine/compile.ts          holds option ─► src/engine/apply-holds.ts (pure)
                         ─► src/engine/segment.ts          same apply-holds.ts, writes narrationTiming
```

**Import rules**

- `src/narration/index.ts` holds types only.
- `src/engine/` imports types from it, and one value lazily in `defaults.ts` (FR-026).
- `src/narration/` may import `src/engine/execution-log.ts` (the log's reader), `src/project/`, `src/validator/`,
  `src/metadata/`, `src/capture/wav.ts` and `src/capture/ffmpeg-recorder.ts` (`locateTools`, :62). It never imports
  `src/capture/controller.ts`, `src/capture/seams.ts`, `src/engine/jobs.ts` or `src/host/`. The project lock belongs to
  `src/cli/import-voice.ts`.
- No module that `export-pack` reaches imports narration. `tests/unit/export-pack-cli.test.ts:469` follows that graph,
  dynamic edges included, and stays unchanged.
- `src/cli/run-command.ts` reaches narration only through the lazy import. `tests/unit/run-gate-cli.test.ts:141` checks
  the static graph and gains `src/narration/importer.ts` and `src/narration/decode.ts` as forbidden modules.

**Threads.** Everything new runs in the Node process, on its one JavaScript thread. `ffprobe` and `ffmpeg` are separate
processes. Nothing runs on the plugin's UI thread, the audio thread or the demo host's main loop.

---

## 3. Module design

### 3.1 `src/narration/index.ts` (types; FR-042, FR-043, FR-049)

```ts
export type VoiceState = 'current' | 'missing' | 'stale' | 'unusable';
export type FileTimingReason =
  | 'no_current_voice' | 'live_bound' | 'segment_limit' | 'timeline_limit' | 'voice_first_off';
export type SegmentFitResult = 'fits' | 'needs_rerecording' | 'does_not_fit' | 'no_voice' | 'not_recorded';

/** What an operation works on. The caller parsed the document, so no operation reads demo.json itself. */
export interface NarrationProject {
  readonly pm: ProjectManager;
  readonly demo: DemoFile;
  /** A status the caller already has; read once otherwise. */
  readonly status?: StatusReport;
}

export interface VoiceTiming {
  readonly narrationSegmentId: string; readonly demoSegmentId: string; readonly state: VoiceState;
  readonly reason?: string;                                          // for 'unusable'
  readonly sha256?: string; readonly durationMs?: number;            // only with state 'current'
}
export type VoiceTimings = ReadonlyMap<string, VoiceTiming>;         // key: demo segment ID

export interface SegmentFacts {
  readonly id: string; readonly startTimeMs: number; readonly contentMs: number;
  readonly holdPoints: readonly HoldPointRef[];                      // time order; one entry per moment
}
export interface NarrationTiming {                                   // the log member of FR-023
  readonly narrationSegmentId: string; readonly voiceState: VoiceState;
  readonly voiceSha256?: string; readonly voiceDurationMs?: number;
  readonly source: 'voice' | 'file'; readonly reason?: FileTimingReason;
  readonly holdPoints: readonly HoldPointRef[];                      // exactly these two members, never `atMs`
  readonly holds: readonly SegmentHold[];
}
export interface PlannedSegment {
  readonly segmentId: string; readonly timing: NarrationTiming;
  /** Present when the live rule cannot fit the segment (FR-022). */
  readonly misfit?: { readonly neededMs: number; readonly roomMs: number; readonly limitMs: number;
    readonly limit: 'live_bound' | 'segment_limit' | 'timeline_limit' };
}

export interface FreezeHold { readonly marker: string | null; readonly atContentMs: number; readonly holdMs: number }
export interface FitSegment {
  readonly kind: 'segment'; readonly segmentId: string; readonly startMs: number; readonly contentMs: number;
  readonly holds: readonly FreezeHold[];
  readonly narration: { readonly narrationSegmentId: string; readonly source: 'voice' | 'estimate';
    readonly startMs: number; readonly endMs: number; readonly voicePath: string | null };
  readonly voiceState: VoiceState;
  readonly result: Exclude<SegmentFitResult, 'not_recorded'>;
  readonly missingMs: number;                                        // the deficit; 0 when none
}
export interface FitGap { readonly kind: 'gap'; readonly afterSegmentId: string; readonly startMs: number; readonly lengthMs: number }
export interface NarrationFit { readonly items: readonly (FitSegment | FitGap)[]; readonly durationMs: number }

export interface Readiness {
  readonly segments: readonly { readonly segmentId: string; readonly narrationSegmentId: string;
    readonly voiceState: VoiceState; readonly result: SegmentFitResult; readonly missingMs: number;
    readonly voiceReason?: string }[];
  readonly previewAllowed: boolean; readonly missingRecordings: readonly string[];
  readonly exportRefusals: readonly string[];
}

export interface NarrationImporter {
  readonly component: 'narration';
  writeScript(project: NarrationProject, outDir: string): Promise<{ readonly text: string; readonly json: string }>;
  importVoice(project: NarrationProject, options: ImportVoiceOptions): Promise<ImportVoiceResult>;
  voiceTimings(project: NarrationProject): Promise<VoiceTimings>;
  planHolds(segments: readonly SegmentFacts[], voices: VoiceTimings): readonly PlannedSegment[];
  segmentResult(project: NarrationProject, segmentId: string, voices?: VoiceTimings): Promise<SegmentFitResult>;
  fit(project: NarrationProject): Promise<NarrationFit>;
  buildNarrationTrack(project: NarrationProject, fit: NarrationFit): Promise<ArtifactEntry>;
  readiness(project: NarrationProject): Promise<Readiness>;
}

export type NarrationErrorName =
  | 'script_write_failed' | 'tools_missing' | 'voice_refused' | 'voice_write_failed' | 'not_recorded' | 'track_write_failed';
```

- The doc comment keeps "import the supplied voice audio and fit it to the timeline" and "Phase 14", which
  `tests/unit/interfaces.test.ts:37` pins.
- It also states the seven adapter aspects as S2 leaves them (FR-043) and the Phase 15 title rule (FR-049).
- `ImportVoiceOptions = { fromDir, confirmText: readonly string[], env, beginWrite: () => Promise<NarrationProject | null> }`.
  `beginWrite` is called once, after the last check and before the first write (section 3.9). It returns the project to
  write through, or null when nothing may be written.
- `ImportVoiceResult` is a union: `{ kind: 'refused', refusals, ignored }`, `{ kind: 'not_started' }` (`beginWrite` gave null), `{ kind: 'imported', imported, unchanged, skipped,
  ignored, warnings, stillMissing, forgotten }` and `{ kind: 'stopped', replaced, notReplaced, message }`.
- `HoldPointRef`, `HoldPoint` and `SegmentHold` come from `src/validator/timeline.ts` (section 3.2), so engine and narration share them.

**`src/narration/errors.ts`** holds `class NarrationError extends Error { name_: NarrationErrorName; data? }`, in the form
of `EngineError` (`src/engine/errors.ts:10-20`).

**`src/narration/constants.ts`** (FR-045, FR-047):

```ts
export const NARRATION_GAP_MS = 300;       // narrationGapMs
export const LIVE_HOLD_MAX_MS = 10_000;    // liveHoldMaxMs, per hold point
export const FREEZE_HOLD_MAX_MS = 3_000;   // freezeHoldMaxMs, per hold point
export const VOICE_FIRST = true;           // changes only by the user's ruling on lane C14
export const SILENCE_WARNING_MS = 500;
export const SILENCE_THRESHOLD = 0.001;    // -60 dBFS, as FFmpeg's silencedetect default
export const DECLARED_LENGTH_SLACK_MS = 100;
export const TOOL_TIMEOUT_MS = 120_000;
export const INPUT_FORMATS = { '.wav': 'wav', '.flac': 'flac', '.mp3': 'mp3', '.m4a': 'mov' } as const;  // lower-case keys
```

**`src/narration/importer.ts`** exports
`createNarrationImporter(deps?: { runTool?: RunAudioTool; fs?: NarrationFs; voiceFirst?: boolean }): NarrationImporter`.
Tests pass `voiceFirst: false`; no command, project file or demo file can reach that member (FR-047).

### 3.2 `src/validator/timeline.ts`: hold points (DS6)

```ts
/** A live hold point. `actionIndex` names a wait or a marker; null is the segment's end. */
export interface HoldPointRef { readonly actionIndex: number | null; readonly marker: string | null }
export interface HoldPoint extends HoldPointRef { readonly atMs: number }
export interface SegmentHold { readonly actionIndex: number | null; readonly holdMs: number }
export function liveHoldPoints(resolved: ResolvedSegment): readonly HoldPoint[];
```

- A marker counts when `ResolvedMarker.holdable` is true (`:207-218`).
- A wait's point is its end: the next action's `atMs`, or `durationMs` for the last action. Only `wait` advances the
  cursor (`:126-128`).
- A wait counts when, at its end, no earlier action has a sounding note, a running transition or a settling must-complete
  action. The three interval tests are those of `holdable`, limited to actions with a smaller index. A note's action index
  is read from its path (`/segments/i/actions/j...`).
- The segment's end always counts.
- Points at one moment count once: the end, else the first marker, else the wait. The result is in time order.
- `resolveSegment` and the validation report do not change.

### 3.3 `src/engine/apply-holds.ts` (new, pure; PD1)

```ts
export function holdMoments(resolved: ResolvedSegment, holds: readonly SegmentHold[]):
  readonly { readonly actionIndex: number | null; readonly atMs: number; readonly holdMs: number }[];
/** The time added before moment `atMs` of action `j`. */
export function shiftAt(moments: ReturnType<typeof holdMoments>, j: number, atMs: number): number;
export function applyHolds(resolved: ResolvedSegment, holds: readonly SegmentHold[]): ResolvedSegment;
```

One rule covers everything. For a moment `T` that belongs to action `j`, the shift is the sum of all holds `h` with

- `h.actionIndex` smaller than `j`, or
- `h.atMs` smaller than `T`.

What follows from it:

| Item | Result |
|---|---|
| A marker that carries a hold | Stays; the time is added after it |
| An action right after the wait or marker, at the same moment | Moves |
| An action before the hold point | Stays |
| A later event of an earlier `play_events` or `play_pattern` | Moves |
| A note, its release, a ramp, a sweep | Never cut: none runs at a hold point |
| The segment's end | Adds to `durationMs` only |

`applyHolds` moves `actions`, `transitions`, `notes`, `markers` and `clears`, and lengthens `durationMs`. It returns the
same object when the list is empty. It does not check whether a point is allowed; `compile` does.

### 3.4 `src/engine/compile.ts` (FR-021, FR-050)

```ts
export interface CompileOptions {
  readonly demoFilePath: string; readonly sampleRate: number; readonly blockSize: number;
  readonly holds?: ReadonlyMap<string, readonly SegmentHold[]>;      // new; key: segment ID
}
export interface CompiledSegment { /* as today */ readonly holds?: readonly SegmentHold[] }  // only when non-empty
```

- After `resolveSegment` (`:263`), `checkHolds` compares the list with `liveHoldPoints` of that resolution, which uses the
  loaded plugin's facts. It refuses with `EngineError('invalid_request')`:
  - an unknown segment ID or action index;
  - a hold at an action that is no hold point;
  - a repeated index;
  - a value that is not a positive whole number.
- `invalid_request` already exists (`src/engine/errors.ts:7`), so the six pinned names stay (PD2).
- `compileSegment` then works on `applyHolds(resolved, holds)`. Everything it derives from `atMs` follows (`:186-220`).
- `midiOf` (`:96-111`): each step of a `sequence` gets `timeMs + shiftAt(j, at + timeMs) - shiftAt(j, at)`. With no shift
  the step object is reused.
- `liveActionOf` (`:114-132`): a `highlight` with `durationMs` grows by every hold whose moment is after the highlight's
  start and at or before its end, both in the file's own times. The result is capped at 600000.
- `checkNotesEnd` (`:175`) stays as the last guard.
- Without holds the compiled value is deep-equal to today's: no new member appears.

### 3.5 `src/engine/narration-plan.ts` (new)

```ts
export interface RunNarration {
  readonly timings: ReadonlyMap<string, NarrationTiming>;            // every segment of the file
  readonly holds: ReadonlyMap<string, readonly SegmentHold[]>;       // only non-empty lists
  readonly warnings: ReadonlyMap<string, Warning>;                   // narration_does_not_fit by segment ID
}
export function planNarration(importer: NarrationImporter, validated: ValidatedDemo, demo: DemoFile,
  voices: VoiceTimings): RunNarration;
```

- It resolves every segment with `resolveSegment`, `indexCatalog(validated.snapshot)` and
  `releaseModel(validated.runConfiguration, validated.pluginFacts)`, as `compile` does (`:257-264`).
- It hands `liveHoldPoints` and the content lengths to `importer.planHolds`.
- The warning text holds the segment, the needed time, its room and the limit it ran into, for example
  `the narration needs 21300 ms, the segment has 5000 ms and live holds can add 10000 ms: recorded with the file's timing`.

### 3.6 Engine changes

**`src/engine/index.ts`, `defaults.ts`**

```ts
export interface EngineDeps {
  /* the six of today */
  readonly createNarration: () => NarrationImporter | Promise<NarrationImporter>;
  readonly onWarning?: (warning: Warning) => void;                   // printed at once by the CLI (PD3)
}
```

- `defaults.ts` gains `createNarration`, which does `await import('../narration/importer.ts')` on the first call.
- `DryRunOutline.segments[]` gains `narration: NarrationTiming`, and the outline gains `warnings: readonly Warning[]`.

**`src/engine/run.ts`**

| Step | Change |
|---|---|
| Dry run (`:171-181`) | Ask `voiceTimings` once, `planNarration` with stage 1's facts, `compile` with the holds, outline with timings and the named segments' warnings |
| `afterLock` (`:256`) | `pm` becomes a fresh `openProject(projectDir)` instead of `inputs.pm`, before the preconditions (`:264`), so nothing recorded between the inputs' read and the lock is written over (PD14). It reads `project.json` only |
| After the preflight and before the session (`:264-300`) | Ask `voiceTimings` once with the document parsed from `inputs.demoBytes`. The answer serves the whole run. No host waits meanwhile |
| Stage 2 (`:306-333`) | `planNarration` with stage 2's result, then `compileStage2` with the holds |
| After `selection` (`:337`) | For each selected segment with a warning: push it to the run's warnings and call `onWarning` once, before the first `take_started` event. A segment that is not selected gives no warning |
| `selection` (`:456-472`), mode `resume` | A finished segment is kept only if the present checks pass and `segmentResult(project, id, voices)` is not `needs_rerecording`. The status read there is passed on |

`demo.json` is not read again. `tests/unit/engine-gate.test.ts:564-583` counts those reads and stays unchanged.

**`src/engine/segment.ts`**

- `RunContext` gains `readonly narration: ReadonlyMap<string, NarrationTiming>` and the warnings by segment.
- `runAttempt` (`:325`) uses `applyHolds(resolveSegment(...), seg.holds ?? [])`.
- An attempt starts with its segment's narration warning in its own list. It does not push it to the run again.
- `#parts` (`:1171-1231`) writes `narrationTiming`.
- Retries reuse the same compiled segment, so the holds are the same.

**`src/engine/execution-log.ts`**: `ExecutionLog.narrationTiming?: NarrationTiming`; `buildExecutionLog` (`:111-141`)
copies it. `DETERMINISTIC_VIEW_EXCLUSIONS` (`:206-222`) does not change, so the member is part of the view (FR-023).

**`src/engine/categories.ts:36-38`**: `WarningName` gains `'narration_does_not_fit'`.

### 3.7 `src/narration/holds.ts` (pure; DS6, DS8)

```ts
export function deficitMs(voiceMs: number, isLast: boolean, contentMs: number, gapMs: number): number;
export function splitHold(deficitMs: number, points: number): readonly number[];   // time order, remainder from the end back
export function planLiveHolds(segments: readonly SegmentFacts[], voices: VoiceTimings,
  options?: { readonly voiceFirst?: boolean }): readonly PlannedSegment[];
export function freezePoints(holdPoints: readonly HoldPointRef[]): readonly { readonly marker: string | null }[];
                                                                                   // the markers, then the end
/** FR-032's fallback: every wait's end, every marker and the segment's end; points at one moment count once. */
export function assumedHoldPoints(segment: DemoFileSegment): readonly HoldPointRef[];
```

- `deficitMs = max(0, ceil(voice + gapAfter - room - 1e-6))`. The tiny subtraction keeps a value that is a whole number in
  exact arithmetic from being rounded up by floating point (PD4).
- `planLiveHolds` walks the segments in file order, whichever segments are selected:
  1. no `current` voice: `file`, `no_current_voice`;
  2. voice first off, and the deficit is at most the freeze bound: `file`, `voice_first_off`;
  3. deficit over `points * 10000`: `file`, `live_bound`;
  4. content plus holds over 120000 (`LIMITS.segmentDurationMsMax`): `file`, `segment_limit`;
  5. the file's end, plus the holds accepted so far, plus this deficit over 600000 (`LIMITS.runDurationMsMax`): `file`,
     `timeline_limit`;
  6. otherwise `voice` with its holds. A deficit of 0 gives `voice` with an empty list.
- The same function gives the run's plan, the dry run's plan and the live rule of the fit. It needs only the number of
  points and their two names, so the fit can pass the points of a log, which carry no time.
- `assumedHoldPoints` needs only the demo file: the cursor times come from the `wait` actions, and no plugin fact and no
  catalog entry is read. The fit uses it for a segment that has no current log with `narrationTiming` (section 3.12).

### 3.8 `src/narration/decode.ts` (FR-011)

```ts
export interface ToolRun { readonly exe: string; readonly args: readonly string[]; readonly timeoutMs: number;
  readonly maxStdoutBytes: number }
export interface ToolOutcome { readonly exitCode: number | null; readonly timedOut: boolean; readonly overflow: boolean;
  readonly stdout: Uint8Array; readonly stderr: string; readonly error?: string }
export type RunAudioTool = (run: ToolRun) => Promise<ToolOutcome>;

export const SPAWN_OPTIONS = { shell: false, windowsHide: true, stdio: ['ignore', 'pipe', 'pipe'] } as const;
export const runAudioTool: RunAudioTool;
export function probeArgs(format: string, file: string): readonly string[];
export function decodeArgs(format: string, file: string): readonly string[];
export function decodeVoice(run: RunAudioTool, tools: { ffmpeg: string; ffprobe: string }, file: string, format: string):
  Promise<{ ok: true; samples: Float32Array; channels: 1 | 2; container: string; codec: string }
        | { ok: false; reason: VoiceRefusalReason; detail: string }>;
```

- `runAudioTool` calls `spawn(exe, args, SPAWN_OPTIONS)` and settles on `'close'`, which Node emits after the process has
  ended and its streams are closed. Its own timer and its own byte count end the process with `child.kill()`.
- The two argument lists are exactly those of FR-011. The path is absolute, so it can never look like an option.
- `maxStdoutBytes` for FFmpeg is 120000 ms of audio at the probed channel count. More than that is `voice_too_long`.
- Any stderr text, a non-zero exit status, a timeout, a missing audio stream, or audio more than 100 ms shorter than
  declared is `unreadable_audio`. The detail names both lengths and suggests WAV or FLAC.
- If the file declares no length, only the length comparison is skipped; every other check still applies (PD5).
- The versions come from one `ffmpeg -version` run through the same function.

`tests/unit/source-scan.test.ts:173, :235` allows `child_process` in one more exact path, `narration/decode.ts`, as it does
for `capture/seams.ts`.

### 3.9 `src/narration/import.ts` (FR-007 to FR-017)

Order of work. Nothing is written before step 7.

1. `locateTools(env, exists)`. Missing: its message, exit 1.
2. List the folder. Match each file by stem and extension.
   - The extension is lower-cased before the lookup in `INPUT_FORMATS`, so `the_mass_voice.WAV` is accepted.
   - The stem is compared as it is. One that differs only in letter case is `unknown_narration_segment`. The names come from
     the directory listing; a path is never probed for existence, because NTFS would answer for the wrong case.
   - `narration-script.txt` and `narration-script.json` never count as `unsupported_format`. They and every other file that
     is no candidate are ignored and listed.
3. Hash each matched source. Compare with the current record:
   - same bytes, same text, asset current: `unchanged`;
   - same bytes, other text, not confirmed: skipped, `voice_recorded_for_old_text`.
4. Probe and decode the rest, one after another, and measure them.
5. Any refusal: return all of them. A folder with no matching file is a refusal too. A folder whose only match is skipped
   in step 3 is not.
6. Call `beginWrite()`, also when every file is unchanged or skipped. Null: return `not_started`. Everything after this
   step uses the project it returned, never the one the checks used.
7. For each asset: write the WAV by temporary file and rename, then `voice/<id>.json`, then
   `pm.record({ kind: 'voice-audio', key, path })`.
8. On a failure in step 7: stop and name what was replaced and what was not.
9. Forget every `voice-audio` key that is no narration ID, before the track is built (PD6).

`src/cli/import-voice.ts` then decides on the track (FR-035): all segments recorded and all voices current means
`fit`, `buildNarrationTrack` and the printed fit. Otherwise it prints what is missing and the next command. This
decision is taken after every import that is neither refused, stopped nor `not_started`, also when every file was
`unchanged`: importing the same folder after a new recording must repeat it.

**`beginWrite` in `src/cli/import-voice.ts` (PD13).** Decoding can take minutes, so the look at the lock at the start is
not enough. In this order:

1. `readLockState`: live or unreadable means `lockHeldLine`, exit 6. A stale lock goes through `recoverStale`
   (`src/engine/jobs.ts:249`), as `run` does (`src/engine/run.ts:187-190`), and its warning is printed.
2. `takeLock` with a new run ID, this process's ID and this command line. The answer `exists` means exit 6.
3. `openProject` again. The SHA-256 of `demo.json` must be the one that was parsed, and the `voice-audio` entries must be
   the ones steps 1 to 5 judged. Otherwise: "the project changed while the files were converted; run import-voice again",
   exit 1.

In all these refusals no voice file, record or manifest entry is written. The lock is held through steps 7 to 9 and the
track. A `finally` calls `removeLock`, so it also goes after a failed step.

**`measureVoice(samples, channels)`** returns frames, `durationMs = frames / 48`, `peakDbfs`, `leadingSilenceMs` and
`trailingSilenceMs`. A silent file, an empty file or a non-finite sample is `voice_empty`.

**Memory (PD7).** Decoded audio stays in memory until every file has passed. A 120 s stereo file takes 46 MB. The timeline
is at most 600 s, so a realistic set stays under about 250 MB. The theoretical worst case is 64 files of 120 s in stereo
(`segmentsMax`, `src/validator/limits.ts:6`), about 2.9 GB; such a set could never fit the timeline.

### 3.10 `src/narration/voice-asset.ts`, `wav-writer.ts`

```ts
export const VOICE_ASSET_SCHEMA_VERSION = 1;
export interface VoiceAssetRecord { /* section 4.2 */ }
export function readVoiceAsset(text: string): VoiceAssetRecord;                    // version first, then the schema
export function voiceStates(project: NarrationProject): Promise<ReadonlyMap<string, VoiceTiming & { record?: VoiceAssetRecord }>>;

export function floatWavHeader(channels: 1 | 2, sampleRate: number, frames: number): Uint8Array;   // 58 bytes
export function writeBinaryAtomic(fs: NarrationFs, target: string, parts: AsyncIterable<Uint8Array> | readonly Uint8Array[]): Promise<void>;
```

| Project status of `voice-audio:<id>` | Record | Voice state |
|---|---|---|
| `not-recorded` or `missing` | any | `missing` |
| `modified` | any | `unusable`, "the WAV was changed" |
| `stale` or `current` | missing, invalid, other version, or names another WAV | `unusable` with that reason |
| `stale` | good | `stale` |
| `current` | good | `current` |

- The WAV layout is the host's own (`host/src/wav_writer.cpp:3-12`): RIFF, an 18-byte `fmt ` with tag 3, `fact`, `data`.
  `readWav` (`src/capture/wav.ts:67`) reads it back unchanged.
- `NarrationFs` has `writeFile`, `append`, `rename`, `mkdir` and `rm`. It is the fault seam of SC-001 and SC-005. The
  rename is retried on `EPERM`, `EACCES` and `EBUSY` by the existing `renameWithRetry` (`src/project/manifest.ts:264`),
  which is exported for this and takes `Pick<FsOps, 'rename'>`. No third copy of the loop is written.
- `writeBinaryAtomic` removes its temporary file on every failure and leaves the old target untouched.

### 3.11 `src/narration/script.ts` (FR-001 to FR-006)

- `buildScript(demo, pronunciation, versions): NarrationScript` and `renderScriptText(script): string`, both pure.
- Entries follow the demo file's segment order.
- Both files are rendered first, then written with `writeFileAtomic` (`src/project/manifest.ts:289`).
- The text form per entry:

```
[1] the_mass_voice
Segment: the_mass (The Mass)
File: the_mass_voice.wav
Estimated duration: 5000 ms
Pronunciation hints: none
Delivery notes: none
Text:
Mass makes one note lighter or heavier. ...
```

Hints are printed one per line as `term -> say as`. A note with several lines keeps its lines.

### 3.12 `src/narration/fit.ts`, `track.ts`, `readiness.ts`

**Fit (FR-027 to FR-033, FR-048)**

1. `pm.status()` says which segments have a current `execution-log`. Any missing: `NarrationError('not_recorded')` with the
   names.
2. Read each log with `readExecutionLog` (`src/engine/execution-log.ts:144`), which checks the version first.
3. Content length = `(content.endSample - content.startSample) * 1000 / audio rate` from the capture record
   (`src/capture/types.ts:173`).
4. Freeze points = the markers of `narrationTiming.holdPoints`, then the end. A marker's position is its `sample` minus
   `content.startSample`, in ms, matched by marker ID and never by path. Points at one moment count once.
5. Deficit from the recorded length and the file's gap. Split it over the freeze points.
6. Result: at most `points * 3000` is `fits`. Otherwise `planLiveHolds` over the file's own lengths decides between
   `needs_rerecording` and `does_not_fit`. It walks **every** segment of the file, because `timeline_limit` depends on the
   earlier ones. The hold points it gets per segment:

   | The segment has | Hold points for the live rule |
   |---|---|
   | a current log with `narrationTiming` | the log's `holdPoints` |
   | a current log without `narrationTiming` | `assumedHoldPoints` (FR-032) |
   | no current log (`readiness`, `status`, `run --resume`) | `assumedHoldPoints` as well, never an empty list (PD15) |

7. A log without `narrationTiming` has one freeze point, the segment's end.
8. Starts accumulate: previous start + content + holds + gap. Each gap with a length above 0 is its own item.
9. A segment without a current voice has the source `estimate`. Its end is cut at the next narration's start, and for the
   last segment at the timeline's end (PD8).

**`segmentResult`** uses the same code for one segment and returns `not_recorded` instead of refusing.

**Track (FR-034).** Positions are `Math.round(startMs * 48)` samples. The header is written first because the length is
known; then silence and assets are streamed to a temporary file, which is renamed to `media/narration.wav` and recorded as
`narration-track`.

**Readiness (FR-036).** One line per reason: no recording, voice missing, voice stale, voice unusable, needs re-recording,
does not fit. A segment with two reasons has two lines.

### 3.13 Commands

| File | Change |
|---|---|
| `src/cli/narration-inputs.ts` (new) | `loadNarrationProject(projectDir, io)`: opens the project; requires `demo-file`, `plugin-metadata` and `validation-report` to be `current`; reads the report (version first, then `validateReportShape`) and requires `valid: true`; reads `demo.json` **once**, requires the SHA-256 of those bytes to equal the report's `demoFile.sha256`, and parses exactly those bytes, because `pm.status()` hashed the file earlier. It returns that hash too. Any miss names `krate-demo validate`, exit 1. Also `isFolderInProject(projectDir, folder)`, the one check for `--out` and `--from`: `isInside` (`src/project/paths.ts:7`) on two `fs.realpathSync.native` results, as `src/project/record.ts:92` does. That resolves junctions, short names and letter case. For a folder that does not exist yet it takes the nearest existing parent |
| `src/cli/narration-script.ts` (new) | Refuses an `--out` inside the project (`isFolderInProject`), creates a missing one, prints the two file names |
| `src/cli/import-voice.ts` (new) | In this order: arguments; lock (`readLockState`, exit 6); inputs; unknown `--confirm-text` (exit 2); **refuses a `--from` inside the project** (`isFolderInProject`, exit 1, before any tool runs); import with `beginWrite` (section 3.9); track; printed lines; lock removed |
| `src/cli/usage.ts` | Two usages; `CommandName` and `ParsedCommand` grow; `--confirm-text` is `multiple: true` |
| `src/cli/run.ts` | Dispatch; the `Exclude` list of `runCommand` (`:30`) grows |
| `src/cli/stubs.ts:4-6`, `help.ts:15-16` | The two stubs leave; `preview` and `export` stay |
| `src/cli/status.ts`, `format-status.ts` | Narration lines after the artifact lines and before the summary |
| `src/cli/run-command.ts` | Passes `onWarning` to stderr; the dry-run text shows source, reason, voice state, holds and warnings, and says the loaded plugin can still move a hold |
| `src/engine/jobs.ts:184`, `src/cli/validation-inputs.ts:223` | The command unions of `lockHeldLine` and `failureLine` grow |

**`status` without a demo file (PD9).** A project whose `demo.json` does not exist gets no narration line: a file that was
recorded and is gone already prints `missing demo-file`, and one that was never made leaves nothing to check. An existing file that cannot be read or fails its
schema gets its own line. A project without narration problems prints exactly what it prints today.

### 3.14 Pronunciation list (FR-038 to FR-041)

| File | Change |
|---|---|
| `src/metadata/types.ts` | `PronunciationEntry { term; sayAs }`; optional `pronunciation` in `Sidecar` and `AuthoringView` |
| `src/metadata/sidecar.ts` | `contentHash` (`:38-48`) sorts the list by term when present. After the schema check, two terms equal in lower case are refused with `sidecar_invalid`, naming both |
| `src/metadata/generate.ts:265-273` | `authoringWith` copies the list sorted by `byKey`, by conditional spread |
| `src/metadata/diff.ts` | `ChangeEntity` gains `'pronunciation'`, matched by term, with a `sayAs` member line, printed last |
| `src/authoring/catalog.ts` | `pronunciation?` by conditional spread, beside `patterns` |

Absent stays absent everywhere, so every existing hash, snapshot and pack keeps its bytes. The list is not in the
`replay-map` part, so changing it makes no recording stale.

### 3.15 Error model

| Situation | Form | Exit |
|---|---|---|
| Wrong arguments, unknown `--confirm-text` | usage text on stderr | 2 |
| Live or unreadable run lock (`import-voice`), at the start or when the writing begins | `lockHeldLine` | 6 |
| `demo.json` or a voice entry changed while the files were converted | one stderr line, nothing written | 1 |
| No current valid report; folder inside the project; FFmpeg missing | one stderr line with the fix | 1 |
| Refused voice files | all refusals, one line each: file, reason, detail; then one line per ignored file | 1 |
| Failure while replacing assets | replaced and not replaced assets | 1 |
| Old recording for a new text | a line, not a failure | 0 |
| Narration that live holds cannot fit | warning `narration_does_not_fit`; outcome and exit unchanged | as the run |
| `fit` with a missing recording | `NarrationError('not_recorded')` with the names | caller's |
| A hold list `compile` refuses | `EngineError('invalid_request')`: a defect, not a user finding | as an engine defect |

---

## 4. Contracts

| Contract | Version | Change | Version checked when read |
|---|---|---|---|
| `contracts/narration/narration-script.schema.json` | 1, new | section 4.1 | contract test; the application never reads it back |
| `contracts/narration/voice-asset.schema.json` | 1, new | section 4.2 | `readVoiceAsset`, before any other member |
| `contracts/execution/execution-log.schema.json` | 1 | optional `narrationTiming`; one warning name | `readExecutionLog` (`:144`), unchanged |
| `contracts/execution/run-record.schema.json` | 1 | one warning name (`:212`) | `readRunRecord`, unchanged |
| `contracts/plugin-metadata/sidecar.schema.json`, `authoring-view.schema.json` | 1 | optional `pronunciation` | `readSidecar`, `readSnapshot`, unchanged |
| `contracts/catalog/catalog.schema.json` | 1 | optional `pronunciation` | contract test |
| Demo file | 1 | none | unchanged |

Every schema stays closed (`additionalProperties: false`). The application's Ajv instances run with `strict: true`, which
also requires every `required` member to be defined beside it, so each fragment below that is not marked as shortened is
complete.

### 4.1 Narration script

```json
{ "$id": "urn:krate-demo:narration-script:v1", "type": "object", "additionalProperties": false,
  "required": ["schemaVersion", "generatedBy", "pluginId", "title", "acceptedExtensions", "pronunciation", "segments"],
  "properties": {
    "schemaVersion": { "const": 1 },
    "generatedBy": { "type": "object", "additionalProperties": false, "required": ["name", "version"],
      "properties": { "name": { "const": "krate-demo" }, "version": { "type": "string", "minLength": 1 } } },
    "pluginId": { "$ref": "urn:krate-demo:presentation:v1:common#/$defs/segmentId" },
    "title": { "type": "string" },
    "acceptedExtensions": { "const": [".wav", ".flac", ".mp3", ".m4a"] },
    "pronunciation": { "type": "array", "maxItems": 256, "items": { "$ref": "#/$defs/term" } },
    "segments": { "type": "array", "minItems": 1, "items": { "$ref": "#/$defs/entry" } } },
  "$defs": {
    "demoId": { "type": "string", "maxLength": 48, "pattern": "^[a-z][a-z0-9]*(?:[_-][a-z0-9]+)*$" },
    "term": { "type": "object", "additionalProperties": false, "required": ["term", "sayAs"], "properties": {
      "term": { "type": "string", "minLength": 1, "maxLength": 64 },
      "sayAs": { "type": "string", "minLength": 1, "maxLength": 128 } } },
    "entry": { "type": "object", "additionalProperties": false,
      "required": ["narrationSegmentId", "demoSegmentId", "demoSegmentTitle", "text", "estimatedDurationMs",
        "pronunciationHints", "deliveryNotes", "expectedFileName"],
      "properties": {
        "narrationSegmentId": { "$ref": "#/$defs/demoId" }, "demoSegmentId": { "$ref": "#/$defs/demoId" },
        "demoSegmentTitle": { "type": "string", "minLength": 1 }, "text": { "type": "string", "minLength": 1 },
        "estimatedDurationMs": { "type": "integer", "minimum": 1 },
        "pronunciationHints": { "type": "object", "additionalProperties": { "type": "string", "minLength": 1 } },
        "deliveryNotes": { "type": ["string", "null"] },
        "expectedFileName": { "type": "string", "pattern": "^[a-z0-9_-]+\\.wav$" } } } } }
```

`pronunciationHints` is `{}` and `deliveryNotes` is null when absent.

### 4.2 Voice record

```json
{ "$id": "urn:krate-demo:voice-asset:v1", "type": "object", "additionalProperties": false,
  "required": ["schemaVersion", "narrationSegmentId", "wav", "measured", "source", "textSha256", "tools"],
  "properties": {
    "schemaVersion": { "const": 1 },
    "narrationSegmentId": { "$ref": "#/$defs/demoId" },
    "wav": { "required": ["sha256", "frames", "channels", "sampleRate", "durationMs"],
      "properties": { "channels": { "enum": [1, 2] }, "sampleRate": { "const": 48000 } } },
    "measured": { "required": ["leadingSilenceMs", "trailingSilenceMs", "peakDbfs"] },
    "source": { "required": ["fileName", "sha256", "container", "codec"],
      "properties": { "fileName": { "type": "string", "pattern": "^[^/\\\\:]+$" } } },
    "textSha256": { "pattern": "^[0-9a-f]{64}$" },
    "tools": { "required": ["ffmpeg", "krateDemo"] } } }
```

The nested objects are closed and typed in the real file; they are shortened here. The pattern on `fileName` keeps a folder
out of the record.

`demoId` is repeated as a local definition in both new schemas, as the execution log already does (`segmentId`,
`execution-log.schema.json:174`). A `$ref` into the demo-file schema would force its `discriminator` keyword and its
presentation schemas on every Ajv instance that reads a voice record. The contract test compares each copy with
`demo-file.schema.json:22`.

### 4.3 Execution log

```json
"narrationTiming": { "type": "object", "additionalProperties": false,
  "required": ["narrationSegmentId", "voiceState", "source", "holdPoints", "holds"],
  "properties": {
    "narrationSegmentId": { "$ref": "#/$defs/segmentId" },
    "voiceState": { "enum": ["current", "missing", "stale", "unusable"] },
    "voiceSha256": { "$ref": "#/$defs/sha256" }, "voiceDurationMs": { "type": "number", "exclusiveMinimum": 0 },
    "source": { "enum": ["voice", "file"] },
    "reason": { "enum": ["no_current_voice", "live_bound", "segment_limit", "timeline_limit", "voice_first_off"] },
    "holdPoints": { "type": "array", "minItems": 1, "items": {
      "type": "object", "additionalProperties": false, "required": ["actionIndex", "marker"], "properties": {
        "actionIndex": { "type": ["integer", "null"], "minimum": 0 },
        "marker": { "oneOf": [{ "$ref": "#/$defs/segmentId" }, { "type": "null" }] } } } },
    "holds": { "type": "array", "items": {
      "type": "object", "additionalProperties": false, "required": ["actionIndex", "holdMs"], "properties": {
        "actionIndex": { "type": ["integer", "null"], "minimum": 0 },
        "holdMs": { "type": "integer", "minimum": 1 } } } } },
  "oneOf": [
    { "type": "object", "required": ["voiceSha256", "voiceDurationMs"], "properties": {
        "source": { "const": "voice" }, "voiceState": { "const": "current" }, "reason": false,
        "voiceSha256": true, "voiceDurationMs": true } },
    { "type": "object", "required": ["reason"], "properties": {
        "source": { "const": "file" }, "reason": true, "holds": { "type": "array", "maxItems": 0 } } } ] }
```

- `#/$defs/segmentId` is the log's own definition (`:174`). It has the same pattern and length as the demo file's `demoId`,
  which narration IDs and marker IDs use, so `src/engine/schemas.ts` loads no further schema.
- `oneOf` says: `voice` has a current voice, its hash and duration, and no `reason`; `file` has a `reason` and no holds.
- The member is not in the top-level `required` list, so a Phase 10 log still reads.
- `buildExecutionLog` validates every log it builds, so a mistake here would fail every attempt. The first test of this
  step builds one log of each source through it.

New fixtures: a valid log with `voice`, a valid log with `file`; invalid ones for `voice` with a reason, `file` with a hold,
an unknown reason, a missing `narrationSegmentId`, and a hold point with an extra member. They join the VALID and INVALID tables of `contracts/execution/execution-contract.test.mjs`.

### 4.4 Plugin metadata and catalog

One definition, `urn:krate-demo:plugin-metadata:v1:authoring-view#/properties/pronunciation`, is used by all three schemas:

```json
"pronunciation": { "type": "array", "maxItems": 256, "items": { "type": "object", "additionalProperties": false,
  "required": ["term", "sayAs"], "properties": {
    "term": { "type": "string", "minLength": 1, "maxLength": 64 },
    "sayAs": { "type": "string", "minLength": 1, "maxLength": 128 } } } }
```

- It is not added to any `required` list.
- Two descriptions are corrected: `catalog.schema.json:5` says "every member required", and
  `plugin-metadata.schema.json:52` lists the arrays the content hash sorts.
- The committed catalog fixture stays as it is, because the example snapshot has no list
  (`tests/unit/authoring-catalog.test.ts:122`). A second valid fixture has one.

### 4.5 `AUTHORING.md`

- Rows after `patterns`: `pronunciation`, `pronunciation[].term`, `pronunciation[].sayAs`. The table is compared with the
  catalog schema by `tests/unit/authoring-doc.test.ts`, so schema and table change in the same step.
- One paragraph tells the author to copy matching entries into a narration entry's `pronunciationHints`. It is prose, not a
  new item of the numbered constraints, whose count that test pins.
- The sentence at `:4-5` is no longer true as it stands. It becomes: "It does exactly what the file says and nothing else,
  apart from the pauses it may add so that a longer narration fits (see Capture markers and narration in `FORMAT.md`), and
  it refuses a file that names anything the plugin does not have."

### 4.6 `FORMAT.md`

The last clause of the sentence at `:769-772` and the sentence after it are replaced by:

> The program may add time to a segment whose recorded narration is longer than its room. It adds the time at the end of a
> `wait` where no earlier note sounds, no earlier ramp or sweep runs and no earlier must-complete action is settling, at a
> holdable marker, and at the segment's end. It keeps a pause of 300 ms after each narration. While recording it adds at
> most 10000 ms at each of these points; afterwards it can only freeze the picture, at a holdable marker or the segment's
> end, for at most 3000 ms each. Quiet waits and holdable markers inside a segment with a long narration spread the added
> time; without them it all falls at the segment's end. Holdability is computed, never declared.
>
> Everything after such a point moves later by the added time, including the later events of a `play_events` or
> `play_pattern` that began before it. A timed highlight that is showing at that point lasts longer by the same time.
> Later segments start later. The order of the actions, and the distances between actions on the same side of a point, do
> not change.

Three other places say something that added time makes incomplete. They change in the same step:

| Place | Change |
|---|---|
| `:660`, class **fixed** | "placed on its exact sample by the host's schedule; it moves only with time added for the narration (see Capture markers and narration)." "never delayed" goes |
| `:699-705`, Timestamps relative to segment start | One sentence at the end of the paragraph: "When the program adds time for a longer narration, a segment lasts longer than this and the later segments start later; the checks and limits here use the file's own times (see Capture markers and narration)." |
| `:590`, `presentation` | After the sentence that names `durationMs`: "A highlight that is showing where the program adds time for the narration lasts longer by that time (see Capture markers and narration)." |

No demo-file member changes, so there is no schema step. All existing examples must still validate in the same step
(`tests/unit/format-doc.test.ts:502`). The limits table is not touched; these three numbers are not in `LIMITS`.

---

## 5. Dependencies

**No npm package is added.** `dependencies` stays `{ "ajv": "8.20.0" }`. No model SDK, speech SDK or MCP library.

| What | Version | Used for | Verified against |
|---|---|---|---|
| Node.js | `^24.12.0` (`package.json`) | `node:child_process` `spawn`: `shell` defaults to false, `windowsHide`, `stdio`, event `'close'(code, signal)` | https://nodejs.org/docs/latest-v24.x/api/child_process.html (v24.24.0) |
| Node.js | same | `node:util` `parseArgs` with `multiple` | already used in `src/cli/usage.ts` (`segment`) |
| ajv | 8.20.0 | the two new schemas | already used (`src/metadata/schemas.ts`) |
| FFmpeg | the user's; checked with `9.1-full_build-www.gyan.dev` | decoding and resampling. Options `-nostdin`, `-v`, `-xerror`, `-protocol_whitelist`, `-f`, `-map`, `-ar`, `-c:a` | https://ffmpeg.org/ffmpeg.html, https://ffmpeg.org/ffmpeg-protocols.html; `ffmpeg -h full` of that build lists `-xerror` and `-protocol_whitelist` |
| ffprobe | same build | channels, codec, container, declared length. Options `-select_streams`, `-show_entries`, `-of json` | https://ffmpeg.org/ffprobe.html; `ffprobe -h` lists all three |
| VST3 SDK, VSTGUI | none | no C++ in this phase | |

- `-of` is an alias of `-output_format` in that build and is still listed. `-print_format` is the deprecated one.
- The demuxers `wav`, `flac`, `mp3` and `mov` and the `f32le` muxer exist in that build.
- `silencedetect` there has the default `noise` 0.001, the threshold FR-012 uses.
- FFmpeg is already required for recording. It is found by `locateTools`, through `KRATE_DEMO_FFMPEG` or `PATH`.

---

## 6. Safety design

| Topic | Rule |
|---|---|
| Where plugins are loaded from | No test loads a plugin. Lanes load Profundum from `build/krate-demo-probes` by the explicit path of lane B14's record |
| Settings locations | Unchanged from Phase 10: the host session's redirected folders and the `seeds` of the reference `run-configuration.json`. The lanes also redirect `TEMP` and `TMP` of `krate-demo metadata` |
| Where files are written | The project (`voice/`, `media/narration.wav`, `project.json`) and the script's `--out` folder. No system temp folder is used. A folder inside the project is refused for `--out` and `--from`, by real path |
| Two commands on one project | `import-voice` holds the run lock while it writes; `run` opens the project after taking it (sections 3.6, 3.9) |
| The user's recordings | Opened for reading only |
| Paths | Only a stem equal to a validated narration ID becomes part of a path. Safe-key and containment checks run again in `pm.record` (`src/project/record.ts:68-90`) |
| Untrusted audio | Separate process, no shell, forced input format, `file,pipe` whitelist, 120 s timeout, byte limit |
| Stopping a decoder | `child.kill()` on timeout or overflow, then the `'close'` event is awaited, so no process is left |
| Stopping the host, releasing notes | Unchanged. A hold adds no sounding note, because no note sounds at a hold point |
| The replay gate | Holds enter only through `compile`, which still takes only an issued `ValidatedDemo` and checks every hold point |
| No input, no coordinates | A hold is named by an action index and milliseconds. Nothing in this phase knows a screen position |

**What never runs in a test:** a real plugin or host, a window, a recording, a write outside the test's temporary folder, a
connection to another machine. Real FFmpeg runs only in `npm run test:narration`.

---

## 7. Test plan

Failing test first in every task. Generated audio only; no media file is committed. No digest over float samples.

### 7.1 Helpers and fixtures

| File | Purpose |
|---|---|
| `tests/helpers/narration-project.ts` | A project on top of `buildEngineProject` with a valid report and a **list of segments the test gives**. Per segment: start time, actions, content length, markers, hold points, the voice asset with its state and length, and whether it has a recording (with or without `narrationTiming`). The default is three segments; SC-012 uses five, and the `timeline_limit` cases place a segment near 600000 ms |
| `tests/helpers/fake-audio-tool.ts` | A `RunAudioTool` that replays recorded outcomes and keeps every call |
| `tests/helpers/fixture-importer.ts` | A `NarrationImporter` with holds the test sets. Also the default in `makeRunContext`, with every voice `missing` |
| `tests/fixtures/narration/` | Expected `reference.txt`, `hints.txt`, `hints-demo.json`, `tool-results.json`. Pinned to LF in `.gitattributes` |

### 7.2 Success criteria

Lanes: **O** = orchestrator (`npm test`), **C** = contract tests, **T** = tooling checks, **N** = `npm run test:narration`
(opt-in, an agent may run it), **U** = a lane of section 10.

| SC | Test file | Test names | Assertion | Lane |
|---|---|---|---|---|
| SC-001 | `narration-script.test.ts` | `the reference file's script equals the committed text`; `hints and notes appear unchanged`; `two exports are byte-identical`; `a failed second write leaves no partial file` | byte comparison; schema check; directory listing | O |
| SC-002 | `narration-script.test.ts` | `refuses without a current valid report` (3 cases); `refuses --out inside the project` (also a folder that does not exist yet); `missing --out exits 2` | exit status, 0 files written | O |
| SC-003 | `narration-import.test.ts` | `records length, silence and peak`; `hashes, container and codec`; `the three warnings import anyway`; `prints duration beside estimate` | 10 ms, 1 ms and 0.1 dB bars; artifact `current` | O |
| SC-004 | `narration-import-refusals.test.ts`, `narration-decode.test.ts` | one per reason of FR-009's table; four for `unreadable_audio`: `exit 183 with partial audio`, `stderr text with exit 0`, `2.48 s decoded of 5.00 s declared, no message`, `timeout`; `a stem in another letter case is unknown`; `no matching file is refused`; `names two bad files`; `the arguments per extension`; `three channels: 0 FFmpeg calls`; `refuses --from inside the project` (3: `<project>/voice`, the same path in another letter case, a junction into the project); `refuses without a current valid report` (3: missing, stale, invalid); `live lock exits 6`; `a lock that appears while a file is decoded exits 6`; `demo.json changed while a file was decoded: exit 1`; `unknown --confirm-text exits 2`; `the process function uses no shell` | exit status; listing and file bytes equal before and after, apart from what the test itself adds; 0 tool calls for the `--from`, report and first lock cases; `project.json` unchanged; literal argument lists written by hand in the test; `SPAWN_OPTIONS.shell` is false and `decode.ts` has one `spawn(` that takes it | O |
| SC-005 | `narration-import.test.ts` | `partial folder`; `a .WAV extension is accepted`; `unchanged file keeps its modification time`; `old recording for a new text is skipped`; `--confirm-text accepts it`; `a removed ID is forgotten, files stay`; `other files and the script files are listed, not refused`; `only an old recording exits 0`; `a failure between WAV and record`; `a failed step names replaced and not replaced assets, exit 1`; `a recording made while a file is decoded keeps its entries`; `the lock is gone after success and after a failed step`; `a stale lock is recovered and the import goes on` | states from `status`; the failure cases replace an existing asset (PD10); in the recording case the fake tool records an `execution-log`, a `screen-recording` and a `plugin-audio` through its own `openProject`, and all three are still in `project.json` afterwards | O |
| SC-006 | `tests/narration-real/ffmpeg.real.test.ts` | `four formats at two rates`; `cut, text and three-channel files are refused`; `an ffconcat list named .wav is refused`; `a playlist reaches no listener` | 10 ms bar; reasons; 0 connections. Fails when FFmpeg is absent | N |
| SC-007 | `engine-holds.test.ts` | `2001 ms split 1000 and 1001`; `items after the marker are 48000 samples later`; `without holds the result is deep-equal`; `refuses` (5 cases); `quiet wait`, `busy wait` (3), `gap inside play_events`, `one moment counts once`; `highlight` (6 cases) | exact samples and times | O |
| SC-008 | `engine-narration.test.ts` | one per bullet, among them `voice for two of three segments`, `live_bound records with the file's timing`, `the loaded plugin's tail removes a marker`, `segment_limit`, `timeline_limit is the same with --segment`, `dry run writes nothing`, `--resume keeps or records again` (4), `voice_first_off`, `a switch option is a usage error`, `a Phase 10 log still reads`; and `onWarning is called once per selected segment that does not fit, before the first take_started`, `an unselected one gives no warning`, `a voice recorded between the inputs' read and the lock keeps its entry`. In `run-cli-run.test.ts`: `the narration warning reaches stderr before the first take` | the fake host's received schedule; log members; exit status; warning count; the order of `onWarning` calls and run events in one list; the order of the stderr lines | O |
| SC-009 | `narration-fit.test.ts` | `200 seeded random timelines`; `8998, 8999, 9000 and 9001 ms`; `a 5000 ms gap is its own item`; `validate after the recording changes no fit`; `an inserted segment changes nothing else`; `a log without narrationTiming`; `a log without narrationTiming, deficit over 3000 ms, quiet waits: needs_rerecording`; `refuses without a recording` | the six invariants of the SC, checked by the test's own arithmetic; the seed is printed on failure | O |
| SC-010 | `narration-refit.test.ts` | `1200 ms more changes one segment's holds`; `no recording hash changes`; `import-voice builds the track`; `only unchanged files after a new recording: the track is built and the fit printed`; `one recording missing: no track` | fits compared; SHA-256 of the recorded files; in the `unchanged` case the track's artifact is `current` again | O |
| SC-011 | `narration-refit.test.ts` | `one text edited: what goes stale`; `needs_rerecording line`; `run --segment on the fake host then gives fits`; `does_not_fit line`; `unusable line`; `unreadable demo.json` | exact set of stale items; exact lines | O |
| SC-012 | `narration-readiness.test.ts` | `exactly five refusals`; `one missing recording`; `a stale log counts the same`; `nothing to refuse`; `an unrecorded earlier segment still uses up the timeline` | list lengths and names. The last case: an unrecorded segment with a current voice and a deficit of 4000 ms, then a recorded last segment that ends at 595000 ms with one hold point and a deficit of 4000 ms. The later one is `does_not_fit`; counting no points for the first would give `needs_rerecording` | O |
| SC-013 | `narration-track.test.ts` | `length, positions and silence`; `mono goes to both channels`; `recorded and current`; `one EPERM on the rename, then success`; `a lasting EBUSY` (2: the track, a voice WAV) | read back with `readWav`; maximum sample difference 0. Through `NarrationFs.rename`: after one `EPERM` the file is there; a lasting `EBUSY` gives `track_write_failed` or `voice_write_failed` with the old target's bytes unchanged; no temporary file is left in any case | O |
| SC-014 | `narration-pronunciation.test.ts`; `metadata-sidecar`, `metadata-diff`, `authoring-catalog`, `authoring-doc` tests; contract tests | `same entries, one order, four outputs`; `hash rules`; `refusals` (4); `change lines` (3); `recordings stay current`; `Profundum's list` | the hash of a sidecar without the list is compared with a value taken before the change | O, C |
| SC-015 | `engine-narration-seam.test.ts` | `a fixture importer's holds are applied exactly`; `a consumer of the types reads fit and readiness`; `one value import from narration`; `the doc comment states the rules` | import scan over `src/engine/`, static and dynamic | O |
| SC-016 | `narration-format-doc.test.ts`; contract test; section 8 gates | `the three numbers`; `FORMAT.md states them`; `the fixed class, the timestamps paragraph and the presentation section refer to Capture markers and narration`; `the chapter says what moves`; `AUTHORING.md names the added pauses`; `wrong schemaVersion is refused by name` | numbers parsed from the chapter; the text "never delayed" is gone from the fixed class; `package.test.ts:253-263` for the dependencies | O, C, T |
| SC-017 | `lane-c14.mjs` | the named checks of section 10.3 | the bar of each check | U |
| SC-018 | `lane-c14.mjs`, then the user's ruling | `comparison.complete` of section 10.3; `the shipped constant equals the ruling` | the ruling is written into the spec | U |
| SC-019 | none | `demo-ci.yml` job `orchestrator-windows`: steps typecheck, lint, vitest, contract tests, no-ai, plugin-names | green on the roadmap's pull request | CI |

### 7.3 Functional requirements

| FR | Proved by |
|---|---|
| FR-001 to FR-006 | SC-001, SC-002; `narration-inputs.test.ts` for the report check, with `demo.json changes between the status read and the parse: refused` (the test wraps `openProject`, as `engine-gate.test.ts:71-96` does) and the cases of `isFolderInProject` |
| FR-007 | `narration-import-refusals.test.ts` (SC-004): the `--from`, report, lock and `--confirm-text` cases; `narration-inputs.test.ts` |
| FR-008 to FR-011 | SC-003 to SC-006; `narration-decode.test.ts` runs the real process function against small Node child scripts: timeout, overflow, exit status, stderr, binary output |
| FR-012 to FR-017 | SC-003, SC-005, SC-010 |
| FR-018 | SC-005, SC-011; `narration-voice-state.test.ts`, one case per row of section 3.10 |
| FR-019, FR-020, FR-022 to FR-025 | SC-008; `voiceTimings` is called exactly once per run and per dry run |
| FR-021, FR-050 | SC-007 |
| FR-026, FR-042, FR-043, FR-049 | SC-015 |
| FR-027 to FR-033, FR-048 | SC-009; `narration-holds.test.ts` covers `splitHold`, `assumedHoldPoints` and the order of the limits |
| FR-034, FR-035 | SC-013, SC-010 |
| FR-036, FR-037 | SC-012, SC-011 |
| FR-038 to FR-041 | SC-014; lane U14 for the corrected list |
| FR-044 to FR-046 | SC-016, SC-019 |
| FR-047 | SC-008, SC-018 |

A further case in `engine-narration.test.ts` covers section 0's first correction: in a run with holds, each logged action's
`cursorMs` and `sample` equal the compiled ones.

### 7.4 Existing tests that change

Only where they pin what this phase replaces. No bar is loosened.

| Test | Change |
|---|---|
| `cli.test.ts:15-20`, `metadata-cli.test.ts:24-29` | The two stub rows go; the commands stay in the command list |
| `interfaces.test.ts` | `narration` leaves the marker-only list; the member list is the new one |
| `engine-api-types.test.ts:76-78` | `EngineDeps` has eight members |
| `source-scan.test.ts:235` | `narration/decode.ts` may start a process; `narration/import.ts` may not |
| `run-gate-cli.test.ts:141` | Two more forbidden modules |
| `helpers/engine-run-context.ts` | A default fixture importer |
| Dry-run text and outline cases | New members and lines |
| `execution-contract.test.mjs` | New fixtures |

### 7.5 C++

None. There is no C++ case, no executable, no tag and no hidden case in this phase.

---

## 8. Build integration

### 8.1 `package.json` and configuration

| Item | Change |
|---|---|
| `test:contracts` | adds `"contracts/narration/*.test.mjs"` |
| `test:narration` | new: `vitest run --config vitest.narration.config.ts` |
| `vitest.narration.config.ts` | as `vitest.capture.config.ts`; includes only `tests/narration-real/**/*.test.ts`; `testTimeout` 300000 |
| `tsconfig.json:21` | `include` gains `vitest.narration.config.ts` |
| `.gitattributes` | `apps/krate-demo/tests/fixtures/narration/** text eol=lf` |

`npm test` collects only `tests/unit/**`, so the opt-in cases never count as skipped. The CI step fails on any skipped test.

### 8.2 CMake, clang-tidy

None. No target, no `CMakeLists.txt`, no scan root and no clang-tidy target changes. Lane B14 builds existing targets.

### 8.3 CI workflow and commit gate

| File | Change |
|---|---|
| `.github/workflows/demo-ci.yml:110` | the new glob |
| `.github/workflows/demo-ci.yml:111`, `:113` | "narration" in the error text and in the notice text |
| `tools/hooks/guard-ci-gates.js:124-130` | the new glob in the `demo-ci.yml` entry |

`node tools/lint-gate-mirrors-ci.js` compares the two lists and must stay green, with its `--self-test`. No job is added.

### 8.4 Gates per task

Run in `apps/krate-demo`, one heavy job at a time:

1. `npm run typecheck`, `npm run lint` (0 warnings).
2. `npx vitest run <the task's files and the tests that read what it changed>`; the whole `npm test` once at the close.
3. `npm run test:contracts` when a schema changed.
4. `npm run check:no-ai`, `npm run check:plugin-names`. From the first lane script on, and at the closing gate, also
   `node tools/lint-demo-no-ai.js --root specs/krate-demo-phase14/evidence` from the repository root. It holds every lane
   script to the application's network rules, without an allowance (`tools/lint-demo-no-ai.js:28-30`).
5. `node tools/lint-gate-mirrors-ci.js` when section 8.3 changed.
6. `npm run test:narration` once after `decode.ts` is done and once at the close, if it changed since.

Not run: any plugin suite, pluginval, clang-tidy, a CPU lane.

### 8.5 Order of work

1. Contracts, `pronunciation` and the documents that must match them.
2. Pure parts: hold points, `apply-holds.ts`, `holds.ts`.
3. `compile` with holds.
4. Decoder, voice record, import; `import-voice`.
5. Script; `narration-script`.
6. Engine wiring, the project opened after the lock, log member, dry run, resume.
7. Fit, readiness, track; `status`; the end of `import-voice`.
8. Profundum's draft list, lane scripts, `lanes.md`, the closing gate.

Steps 1, 2 and 5 are independent of each other.

---

## 9. Plugin-side changes

| Plugin | File | Change |
|---|---|---|
| Profundum | `plugins/profundum/demo/metadata.json` | the `pronunciation` list: data read by the application, not built into the plugin |

- No `editor.uidesc` change, so no XSLT transform. The default look cannot change.
- No parameter, state or `process()` change. The editor-baseline, state-path, allocation and block-rate lints have nothing
  new to check.
- Every `term` must occur elsewhere in the sidecar or in `plugins/profundum/MANUAL.md` (SC-014). The implementer drafts the
  list; the user corrects it in lane U14.

---

## 10. Lanes that need the user or the main loop

No agent runs these. Scripts live in `specs/krate-demo-phase14/evidence/`, each with an entry in `evidence/lanes.md` in the
form of Phase 10's register.

**Shared rules**

- Each script takes no argument, except the folder argument of `u14-record.mjs`.
- A failed precondition is exit 2, before anything is launched or written. A failed check is exit 1. A pass is exit 0.
- The last line is `<lane>: PASS <n>/<n> checks` or `<lane>: FAIL ...`.
- `lane-common.mjs` re-exports Phase 10's helpers and adds this phase's `RECORDS_DIR`, `phaseBase()` (from
  `records/start.md`) and `requireLaneB14ForHead()`.
- Scratch is `F:/tmp/krate-demo-phase14/`. No media enters the repository.

**Order:** B14, U14, the commit of the corrected list, B14 again, C14, the user's ruling, CI.

### 10.1 Lane B14: the phase build (main loop)

| Field | Value |
|---|---|
| User first | Nothing |
| Preconditions | Machine idle; both install switches OFF (`checkInstallsOff`); `tools/check-build-warnings.js` present |
| Script | `lane-b14-build.mjs` |
| Runs | `"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target Profundum krate_demo_host KrateDemoFixture -- -m:2 /nr:false`, then `node tools/check-build-warnings.js <log>` |
| Record | `records/lane-b14/build.log`, `result.json` (HEAD, each binary's path and SHA-256) |

### 10.2 Lane U14: the list and the voice (user)

| Step | Who | What |
|---|---|---|
| 1 | main loop | `u14-prepare.mjs`: creates the reference project in the scratch folder (`init`, `metadata`, `validate`) and writes the script and the current list to `F:/tmp/krate-demo-phase14/u14/` |
| 2 | user | Corrects `pronunciation` in `plugins/profundum/demo/metadata.json` |
| 3 | user | Records the three segments from any source, named as the script says, into one folder, and keeps that folder |
| 4 | main loop | `node u14-record.mjs <folder>`: checks that the sidecar reads and that exactly three files match |

Record: `records/lane-u14/record.json` with the list's hash and each file's name, length and SHA-256, without the folder.
The list's hash is the SHA-256 of `canonicalJson` (`src/project/canonical.ts:6`) over the list sorted by `term`. One function
in `lane-common.mjs` computes it for U14 and C14.
The folder path stays in a local file under the scratch folder, where lane C14 reads it.

### 10.3 Lane C14: both approaches (main loop, on the user's prepared desktop)

| Field | Value |
|---|---|
| SC | SC-017, SC-018 |
| User first | Unlocks the desktop and leaves it; turns notifications off; FFmpeg found |
| Preconditions | Those of lane C10, `requireLaneB14ForHead()`, and hashes of the voice files and the committed list equal to U14's record |
| Script | `lane-c14.mjs` |
| Runs | The five steps of the spec's lane section. Every command is `node src/cli/main.ts ...`; every log and record is read with the application's own readers, version first |
| Source lengths | Measured by the script: decode to 16-bit PCM at the source's own rate and count the samples |
| Replacement in step 4 | The script adds 1000 ms of silence to a copy with FFmpeg's `apad` filter |
| Record | `records/lane-c14/`: `comparison.json`, the fits, execution logs, voice records, `result.json`. The two system listings stay local (`.gitignore:112`) |
| Checks | The table below, one named check per bar of SC-017 and SC-018 |
| Pass | Every check passes: `lane-c14: PASS <n>/<n> checks`, exit 0. One failed check gives `lane-c14: FAIL <ids> (<k>/<n> checks passed)`, exit 1. A check that could not run, because an earlier step failed, counts as failed and names the reason. The script writes what it has measured in both cases |

"Fit" below is what `createNarrationImporter().fit` returns for the project. Every comparison is the script's own arithmetic,
never a verdict the application printed.

| Check | SC | Passes when |
|---|---|---|
| `commands` | SC-017 | Every `krate-demo` command of the five steps ends with exit status 0 |
| `fits.result` | SC-017 | Project B after step 3: every segment's result is `fits` |
| `fits.overlap` | SC-017 | Project B after step 3 and after step 4: no narration ends later than the next one starts |
| `duration.<id>` | SC-017 | For every imported source, the replacement of step 4 included: the stored duration is within 10 ms of the length the script measured |
| `replace.fit` | SC-017 | Before and after step 4, the content length, holds, narration length and result of every segment but the replaced one are equal |
| `replace.hashes` | SC-017 | Before and after step 4, the SHA-256 of every `execution-log`, `screen-recording` and `plugin-audio` file of project B is equal: 0 changed |
| `content.<id>` | SC-017 | For every segment recorded with live holds: the recorded content length is within 1 ms of the file's length plus the log's holds. The number of such segments is recorded |
| `pack.list` | SC-017 | In both projects, the list in the exported `catalog.json` has the hash of U14's record |
| `listings` | SC-017 | `specs/krate-demo-phase3/evidence/system-listing.mjs --compare` finds the listings before and after identical |
| `comparison.complete` | SC-018 | `comparison.json` holds both approaches, each with every segment of the file and every member listed below; every number is finite and every retry or failed take has a category |

The numbers of `comparison.json` are measurements for the ruling; none of them has a bar here.

`comparison.json`, per approach (`estimates_first`, `voice_first`):

- per segment: narration length, room, holds with their kind, result, freeze time, takes, retries and failed takes with
  their category;
- in total: final length and time spent recording, the first full recording kept apart from later ones (DS12).

### 10.4 The ruling and CI

| Lane | User does | Record |
|---|---|---|
| Ruling | Reads `comparison.json` and rules on voice first, and on the three limits if wanted | Written into the spec (SC-018). If it differs, the constant, `FORMAT.md` and their tests change in one step |
| CI | Opens the roadmap's pull request | `lanes.md` "PENDING-CI": run URL and result of `orchestrator-windows` |

**Not needed:** pluginval, `tools/gen-screenshots.js`, clang-tidy, a CPU lane, an authoring trial.

**Stop rule.** A failed lane stops the order. The cause goes to the user before any bar is touched; no bar is changed. After
a code fix the order starts again at B14.

---

## 11. Risks and mitigations

| Risk | Mitigation |
|---|---|
| R1. `compile` and `runAttempt` move actions differently | One function, `applyHolds`, for both; the case at the end of section 7.3 |
| R2. A hold cuts into a sound | `compile` checks every point against the loaded plugin's facts; `checkNotesEnd` stays; the busy-wait cases of SC-007 |
| R3. Longer takes with idle picture trip a capture check | Lane C14 counts failed takes of both approaches; the constant can be turned off by ruling |
| R4. The run and the fit disagree about what fits, so `--resume` records again forever | Both use `planLiveHolds`; the log stores stage 2's points; the resume cases of SC-008. Only a segment without a log has assumed points (PD15). Its first recording writes the real ones, so a wrong guess can cost one extra take, never an endless one |
| R5. An FFmpeg version behaves differently | The checks do not rely on one exit status: any non-zero status, any message or a short result refuses. `npm run test:narration` runs on the installed build |
| R6. A harmless FFmpeg message refuses a good file | `-v error` prints errors only. The refusal shows the message, and the user can export WAV or FLAC |
| R7. Reading voice states hashes all project files, recordings included | Once per run, before the host starts; one status report is passed through one operation |
| R8. `run` and `import-voice` overlap, and one writes its old copy of `project.json` over the other's entries: a finished take is lost, or a new voice reads `missing` | `import-voice` takes the lock before its first write and opens the project again under it (PD13); `run` opens the project again after taking the lock (PD14). A run that starts while files are decoded wins, and the import exits 6. Tested from both sides (SC-005, SC-008). What remains: `validate` and `metadata` only look at the lock when they start, as today, so one of them running beside an import can still drop an entry. It then reads `missing` or `not-recorded` in `status`, no file is lost, and repeating the import or `validate` restores it |
| R9. Decoded audio fills the memory | 46 MB per file at most; accepted for sets that far exceed any valid timeline (section 3.9) |
| R10. An orphaned stale log or voice entry blocks the track | Orphan voices are forgotten before the track is built. If recording the track is refused, the message names the entry and `krate-demo run` |
| R11. Float rounding makes a hold 1 ms too long | The rounding guard of section 3.7 and the 8998 to 9001 ms cases |
| R12. Lanes B10 and C10 of Phase 10 are still to be run again | They are independent; this phase starts from their code. A fix there that touches `run.ts`, `segment.ts` or `compile.ts` is merged first |

---

## 12. Plan decisions

| PD | Decision | Why |
|---|---|---|
| PD1 | Holds are applied by one pure module that `compile` and `runAttempt` share | The spec's "change only to write `narrationTiming`" would log wrong times |
| PD2 | A refused hold list is `invalid_request` | The error exists; a new name would change a pinned list for a defect no user can cause |
| PD3 | The warning is printed through an optional `EngineDeps.onWarning` | The run-event schema is closed and needs no new event type for one line |
| PD4 | Deficits subtract 1e-6 ms before rounding up | Keeps whole values whole |
| PD5 | A file that declares no length skips only the length comparison | FR-009's list is closed and does not name this case |
| PD6 | Removed narration IDs are forgotten after the import and before the track is built, also when every file was unchanged or skipped | The track's input is the whole `voice-audio` set (`src/project/kinds.ts:93-106`), so an orphan would block it. A clash of letter case cannot occur: `demoId` is lower case only (`contracts/demo-file/demo-file.schema.json:22`) |
| PD7 | Converted audio stays in memory until every file has passed | Nothing may be written before that, and the application writes in no other folder |
| PD8 | The last segment's estimate is cut at the timeline's end | FR-031 names only "the next narration's start", which the last one lacks |
| PD9 | `status` adds no line for a demo file that was never made | There is nothing to check yet, and a recorded file that is gone has its `missing demo-file` line |
| PD10 | A failure between the WAV and its record leaves a *replaced* asset `unusable`; a first import stays `missing` | FR-018: without an artifact entry the state is `missing` |
| PD11 | Voice timings are asked after the lock, the input checks and the preflight, before the host starts | FR-019 asks for "after the lock"; this way no host waits and a refused run does no extra work |
| PD12 | SC-006's listener is `specs/krate-demo-phase14/test-support/loopback-listener.mjs`, the only file of that folder, started by the test as a child process. It is the one deliberate listener of this phase: test-only, bound to 127.0.0.1, and outside the no-AI check by decision | The no-AI lint covers all of `apps/krate-demo/`, and no allowance may be added. Kept apart from `evidence/`, so that the check can run over every lane script (section 8.4) |
| PD13 | `import-voice` holds `execution/run.lock` from its first write to the end of the track. It recovers a stale lock instead of only ignoring it | The two commands write the same `project.json`. `takeLock` creates the file only when none exists (`src/engine/jobs.ts:196`), so a dead run's lock has to go first; `recoverStale` does that as the next `run` would. The outcome the spec names stays: a stale lock stops no import. The lock names the command in `commandLine`; the contract does not change |
| PD14 | `run` opens the project again after taking the lock | PD13 alone does not help when `run` opened the project before the import wrote and takes the lock after it |
| PD15 | A segment without a current log counts its assumed hold points in the live rule | FR-032 gives this fallback for a log without the member. Counting none would drop the segment's holds from the 600000 ms sum and make the fit disagree with the run |

**Open questions for the user:** none before the build. The ruling on voice first after lane C14 is already scheduled
(SC-018).
