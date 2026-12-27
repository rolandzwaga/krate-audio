# Krate Demo Phase 22: Demo Formats and Publishing Presets. Technical plan

**Status:** DRAFT plan for the reviewed spec. No implementation yet. Windows only (user ruling 2026-12-15).
**Date:** 2026-12-27. **Base:** `feat/krate-demo` at `7ffd2ef21`.
**Spec:** `specs/krate-demo-phase22/spec.md` (DS1 to DS14, FR-001 to FR-073, SC-001 to SC-036). Plan decisions (PD) are listed in
section 12. Where a spec row itself has to say more, section 0.1 holds the text, and step 0 of section 8.5 writes it into the spec.

**THE APPLICATION CONTAINS NO AI.** Nothing here adds a model call, a speech service, an MCP server or a network call. The only processes
this phase starts are the local `ffmpeg` and `ffprobe`, through the one module that starts them today.

---

## 0. Reading guide and corrections to the spec

Paths are relative to `apps/krate-demo/` unless they start with `specs/`, `tools/`, `plugins/` or `.github/`. `EV/` is
`specs/krate-demo-phase22/evidence/`. Every `file:line` was read for this plan in the working tree at `7ffd2ef21`. Phase 25 is planned
for the same tree and changes `rules.ts`, `tables.ts`, `FORMAT.md`, `AUTHORING.md`, the catalog schema and the examples too. So a task must
find code **by its name, not by the line**.

| # | Spec says | What the code or the tool shows | Effect |
|---|---|---|---|
| C1 | Today's export has two `elst` boxes | With a chapter track it has **three** (measured, FFmpeg 9.1) | Tests ask for "more than 0" in the default export and for exactly 0 in a preset export |
| C2 | FR-051: no edit list, at most 1024 samples given up, and SC-023: the sound's length within one frame | Without an edit list the AAC track is padded to whole packets of 1024 samples. It was up to **21.3 ms** too long, more than a frame at 60 fps, so `checkStreams` (`src/assembly/check.ts:97`) would refuse the file | The copied sound gets the bitstream filter `setts`, which shortens the last packet's duration. Measured exact (section 1.1, PD13) |
| C3 | FR-034 lists the prose kinds | The change list has one more entity, `covered` (Phase 18, `src/metadata/diff.ts:13`, :242) | It counts as prose (PD8) |
| C4 | FR-013: the wait's own end "is always one of" the hold points | `liveHoldPoints` replaces every point at the segment's last moment by the end (`src/validator/timeline.ts:111`), also when actions still follow the wait there. A hold at the end would not move them | A narration wait with an action after it keeps its own point beside the end (PD5) |
| C5 | Holds of a wait appear "in the existing places" | `import-voice` prints every freeze without a marker as `at the end` (`src/cli/import-voice.ts:90`). That would be wrong for a wait in the middle | `FreezeHold` gets an optional member and the text `the narration wait` (PD6) |
| C6 | SC-009 and SC-019 use `buildAssemblyProject` | The helper changes the sample rate and leaves the log's `actions` as they are, because "no assembly code reads them" (its comment on `makeRecording`). `fit.ts` reads them from now on | The helper converts `actions[].sample` to the new rate (section 7.1) |
| C7 | SC-004: "the committed Profundum snapshot" | There are two. `plugin-metadata.json` has no presentation schema, and `fittingExamples` then drops every example that shows a page (`src/authoring/examples.ts:101-104`) | SC-004 uses `tests/fixtures/demo-files/profundum/plugin-metadata-presentation.json` (1.1.3.1, 73 plugin presets, 15 features, 275 elements) |
| C8 | FR-012 has both rules "at the end of a narration wait" | FR-013: only the first narration wait decides | `narration_wait_not_quiet` judges every one, `narration_wait_too_short` only the first (PD4) |
| C9 | FR-062: the larger size "at which the whole title fits" | `breakLines` breaks at words, and cuts words only when that needs too many lines (`src/assembly/text.ts:17-37`) | "Fits" means: broken at words, within the lines. Else the smaller size, with today's fallback (PD16) |
| C10 | E22 may use the kept project below `F:/tmp/krate-demo-phase16/` | `node tools/clean-test-output.js --apply` deletes all of `F:/tmp` and `build/krate-demo-probes`. The phase workflow runs it when a phase closes (`.claude/workflows/krate-demo-phase.js:899-907`) | `lanes.md` says so, and names L22's project as the second way (section 10) |
| C11 | "the plan may merge or rename modules" | `withStale` matches a stale entry by its kind only (`src/cli/status.ts:85`) | It also compares the key (section 3.9) |

### 0.1 Text that step 0 puts into `spec.md`

Nothing here relaxes a requirement.

- **R1, table "Checked while writing", row "Edit lists", and FR-051.** The row says "three `elst` boxes when the file has chapters, else
  two". FR-051 gets: "The sound's track ends with the assembly's last sample, not with the encoder's last whole packet."
- **R2, FR-034.** After "every page, feature, hint and pronunciation line" comes ", and every line of the relation of covered elements".
- **R3, FR-013.** Gets: "When other actions follow the wait at the segment's last moment, the wait's end keeps its own hold point beside the
  segment's end, so that these actions move too."
- **R4, FR-018.** Gets: "`import-voice` names a freeze there `at the narration wait`."
- **R5, FR-012.** Gets: "The error is judged for every narration wait, the warning for the first of a segment only."
- **R6, FR-062.** Gets: "A title fits when it needs no more lines than the quarter holds with its lines broken at words. When it fits at
  neither size, the smaller one is used and lines are filled to their limit, as P15 does. A line is as high as its font size."
- **R7, SC-004 and SC-012.** SC-004 names `plugin-metadata-presentation.json`. SC-012's table gets the row "a covered relation changed |
  any | `valid` | none".
- **R8, FR-028.** Gets: "An old snapshot that cannot be read has no known version. It is not kept, and an existing previous snapshot stays."
- **R9, edge case "The process ends between two of the four moves into place".** "The hashes no longer match" becomes "The hashes no longer
  match, or a file is missing".

---

## 1. Summary

New for the user:

1. Seven new values of `demoType`, each with a range, a template and a Profundum example.
2. `"untilNarrationEnds": true` on a `wait`.
3. `krate-demo catalog-diff <old snapshot> <new snapshot> [--demo <demo.json>]...`, `export-pack ... [--changes-from <old snapshot>]`, and
   `metadata/plugin-metadata.previous.json`.
4. `krate-demo export <projectDir> [--preset <id>]` for five destinations, with a thumbnail.

What this phase does **not** have: no C++, no CMake change, no native thread, no JSON-RPC method and no change of the host protocol, the
Presentation API or the capture record. No plugin source, state, `process()` or `editor.uidesc` change. No new npm package. No
`demo-ci.yml` change.

### 1.1 What was checked for this plan

FFmpeg and ffprobe `9.1-full_build-www.gyan.dev` on the development machine, 2026-12-27, on generated media in a temporary folder that was
deleted afterwards. The two steps were those of the application: `f32le` to AAC in an `.m4a`, then `-c:a copy` into an MP4 with chapters.

**Picture against sound** (a white flash and a click at the same time; negative = the sound is early):

| Arguments | 30 fps | 60 fps | `elst` boxes |
|---|---|---|---|
| Today's export (`+faststart`) | +0.13 ms | +0.13 ms | 3 |
| `-use_editlist 0` alone | -45.21 ms | -11.87 ms | 0 |
| `-use_editlist 0 -movflags +faststart+negative_cts_offsets` | +21.46 ms | +21.46 ms | 0 |
| The same, first 1024 samples cut before the encoder | 0.02 to 0.13 ms | 0.02 to 0.13 ms | 0 |

The last form was tried with 128 and 384 kbit/s. Its boxes are `ftyp moov free mdat`, the first picture frame is at 0 and the chapters are
right.

**Length of the sound without an edit list.** For 1, 512 and 1023 samples more than whole packets, with H.264 at 30 and 60 fps and HEVC at 60:

| | Wanted | Got |
|---|---|---|
| Without `setts` | 2986.69 ms | 3008.00 ms |
| Without `setts` | 2997.33 ms | 3008.00 ms |
| With `setts` | every case | the wanted length; a full decode with `-xerror` is clean, still 0 `elst` boxes |

**Bit rate of the sound** that ffprobe reads, for 128, 256 and 384 kbit/s (SC-023 allows 5 %):

| Sound of 10 s, stereo | Largest difference |
|---|---|
| Two tones | 0.1 % |
| Pink noise, white noise, different in both channels | 0.2 % |
| The same pink noise in both channels | 1.0 % (at 384 kbit/s) |

**Thumbnail graph** (section 3.8), at 1080 × 1920 and 1920 × 1080: the background was exactly 20, 20, 20, the edges of the picture exact, the
text 255 and only in the top quarter, and the frame the wanted one. ffprobe reads `mjpeg`, the size and `yuvj420p`, and a decode is clean.
FFmpeg prints a warning about the pixel format at `-v warning`, none at `-v error`, which the application uses.

**Import graphs** (computed with `tests/helpers/import-graph.ts`): `src/cli/export-pack.ts`, `src/engine/run-configuration.ts`,
`src/cli/validation-inputs.ts` and `src/validator/gate.ts` reach none of the four modules that start a process (`src/assembly/ffmpeg.ts`,
`src/capture/seams.ts`, `src/host/launcher.ts`, `src/narration/decode.ts`). So `catalog-diff` can be built from them (FR-020).

**Not run:** no test, build, plugin or host. **Not verified here:** how a real player or the destinations treat the file. The checks are on
the file, as the spec asks.

---

## 2. Architecture

```
 demo.json --> validator --------------------------------> report, outline
               demo-types.ts   (ranges)                        |
               timeline.ts     (narration wait) --+            v
                                                  |      engine/narration-plan.ts --> narration/holds.ts   while recording
 execution log (actions, markers) ----------------+----> narration/fit.ts --------> narration/holds.ts   after it
                                                               |
 publishing/<id>.json --> assembly/publishing.ts               v
        |                         |                    assembly/build.ts <-- assembly/layout.ts  (wide | upright)
        |                         +--> settings, audio bit rate --^   |
        v                                                             v
 cli/export.ts --preset <id> ---------------------------> assembly/thumbnail.ts, render.ts --> check.ts, mp4-boxes.ts
        |                                                                    |
        +--> publish/.work/  --(all four checked)--> publish/<id>/  --> manifest

 old and new snapshot --> metadata/diff.ts --> ChangeLine[] --+--> cli/metadata.ts
                                                              +--> cli/catalog-diff.ts <-- metadata/changed-uses.ts <-- demo files
                                                              +--> authoring/change-report.ts --> changes.json
```

- Everything runs on Node's main thread. FFmpeg is a child process with threads of its own. There is no native code.
- `demo-types.ts`, `changed-uses.ts`, `layout.ts`, `holds.ts` and the new functions of `timeline.ts` are pure.
- `assembly/ffmpeg.ts` stays the only file of `src/assembly/` that starts a process.

### 2.1 Order of `export --preset <id>`

1. Parse. A wrong command line: exit 2.
2. Read the presets. Unknown ID: exit 2 with the list. The chosen file broken: exit 1 with file and place. Nothing is written yet.
3. The steps of today (`withAssemblyProject`, `src/cli/assembly-inputs.ts:169-218`): the lock, the first load, `render-configuration.json`, the
   tools, then all again under the lock.
4. Remove `render/.work` and `publish/.work`. Lay the preset over the settings. Print one line per replaced member.
5. The refusals of today (`src/cli/export.ts:35-40`): exit 1.
6. The fit. Compare the video's length with `maxDurationMs`: exit 1. FFmpeg has not been started.
7. Bring the narration track up to date.
8. Build the assembly and the SRT text in memory. If all four artifacts are `current` and both texts are equal to the files: `up to date`,
   exit 0.
9. Write `assembly.json` and `subtitles.srt` to `publish/.work/`. Render the thumbnail there, then the video. Each is checked before it is
   moved out of `render/.work`.
10. Make `publish/<id>/`. Move the earlier four files aside into `publish/.work/previous/`, `video.mp4` first, then the new four into place. When a
    move fails, everything is put back and the command ends with `write_failed`, exit 4 (section 3.9, "Moves").
11. Record the four artifacts. Print the result lines of today and `thumbnail: publish/<id>/thumbnail.jpg`.
12. Always: remove both work folders and the lock.

A stop is seen before step 10 for the last time. The moves are at most eight renames and are not interrupted.

---

## 3. Module design

### 3.1 The types: `src/validator/demo-types.ts` (new)

```ts
export type DemoType = 'short_feature_walkthrough' | 'product_overview' | 'full_feature_walkthrough' | 'feature_deep_dive'
  | 'preset_showcase' | 'sound_design_tutorial' | 'promotional_clip' | 'feature_update';
export interface DemoTypeRange { readonly id: DemoType; readonly minDurationMs: number; readonly maxDurationMs: number }
/** In the order of FR-001. The one place of the 16 numbers. */
export const DEMO_TYPES: readonly DemoTypeRange[];
/** The types whose template asks for talk, then listen. */
export const IN_DEPTH_TYPES: ReadonlySet<DemoType>;
export function demoTypeRange(id: string): DemoTypeRange | undefined;
```

- `src/validator/types.ts:53`: `demoType?: DemoType`, and `wait` (:27) gets `readonly untilNarrationEnds?: true`.
- `src/validator/semantic-segments.ts`, `segmentFindings`: after the run is computed (:97-99), `demo_type_duration` at `/demoType` when
  - `valid('/demoType')` and `demoTypeRange(doc.demoType)` is found,
  - `doc.segments` is an array as long as `segments`, so every segment resolved,
  - this call emitted no `segments_out_of_order`, and
  - the run is outside the range. `allowed` is `{ min, max }`; `emit`'s rule union (:42) grows by the ID.
- `src/validator/tables.ts`: `AuthoringTables` gets `readonly demoTypes: readonly DemoTypeRange[]`.

Four rows in `src/validator/rules.ts`. Texts are written for authors and name no number:

| ID | Severity, phase | Where |
|---|---|---|
| `demo_type_duration` | error, semantic | `/demoType` |
| `narration_wait_not_quiet` | error, semantic | the wait, `/segments/<i>/actions/<j>` |
| `narration_wait_too_short` | warning, quality | `/narration/<j>/estimatedDurationMs` |
| `narration_wait_missing` | warning, quality | `/demoType` |

The comment that counts the rules becomes "see `RULES`", because Phase 25 changes the count too (FR-073). `planCheck` is null for all four.
No file of `contracts/validation-report/` lists the rules, so nothing changes there.

### 3.2 The narration wait in the validator: `src/validator/timeline.ts` (change)

```ts
export interface ResolvedAction { /* as today */ readonly untilNarrationEnds?: true }   // written only when the file has it
/** The first narration wait of the segment, with its planned end; it alone decides (FR-013). */
export function narrationWaitOf(resolved: ResolvedSegment): { readonly actionIndex: number; readonly endMs: number } | undefined;
/** Whether a note of a later action follows any narration wait of the segment (FR-008, FR-019). */
export function hasUsedNarrationWait(resolved: ResolvedSegment): boolean;
```

- `quietBefore` (:81) becomes `firstRunningBefore(resolved, actionIndex, t): string | undefined`, which gives the path of the first note,
  transition or settling action that still runs. `quietBefore` is `=== undefined` of it, so the two rules cannot disagree (FR-012).
- `timelineFindings`: for each action with `untilNarrationEnds`, `narration_wait_not_quiet` at its path when `firstRunningBefore` finds one.
  The message holds that path.
- `liveHoldPoints` (:94-113): the point of the first narration wait is protected. A marker at the same moment does not replace it, and when
  an action follows the wait at the segment's last moment, the wait's point is kept and the end is added after it (C4). When the wait is the
  last action, the segment's end stands for it, as today.
- `src/validator/quality.ts`: `narration_wait_too_short` in the loop of `narration_overruns_segment` (:82-95), compared with
  `narrationWaitOf(segment).endMs` and without the 300 ms. `narration_wait_missing` once, when the type is in `IN_DEPTH_TYPES`, every segment
  resolved and none `hasUsedNarrationWait`.
- `outlineOf` (`src/validator/report.ts:79-98`) copies named members only, so the report's shape stays.

### 3.3 The narration wait in the holds: `src/narration/holds.ts`, `fit.ts`, `src/engine/narration-plan.ts` (change)

`SegmentFacts` (`src/narration/index.ts:28-31`) gets:

```ts
/** The segment's first narration wait and its end in the file's timing; absent without one. */
readonly narrationWait?: { readonly actionIndex: number; readonly endMs: number; readonly isLastAction: boolean };
```

New in `holds.ts`:

```ts
/** FR-013: the missing time up to the wait's end; NARRATION_GAP_MS counts for the last segment too. */
export function waitDeficitMs(voiceMs: number, waitEndMs: number): number;   // the 1e-6 of deficitMs applies
/** The points at which that time may be added: all when the wait is the last action, else those at or before it. */
export function pointsUpTo(wait: SegmentFacts['narrationWait'], points: readonly HoldPointRef[]): readonly HoldPointRef[];
```

- `planLiveHolds` (:31): with a `narrationWait` the deficit is `waitDeficitMs`, and the points for the split, `liveBoundMs` and the
  comparison of `voice_first_off` are `pointsUpTo`. `misfit.neededMs` is the voice plus 300, `roomMs` the wait's end. `timing.holdPoints`,
  which goes into the log, stays the **full** list, because the fit reads markers from it. Without a `narrationWait` every line runs as today.
- No second check against the segment's own room is needed: the wait's end is at or before the segment's end.
- `freezePoints` (:85) needs no change: for the points up to a wait it gives their markers and one more point without a marker, the wait.
- `assumedHoldPoints` (:90) protects the narration wait's entry as `liveHoldPoints` does.
- `planNarration` (`src/engine/narration-plan.ts:44-48`) fills `narrationWait` from `narrationWaitOf(resolved)`.
- `src/engine/apply-holds.ts` and `checkHolds` (`src/engine/compile.ts:245-260`) stay as they are. A hold at a wait's index already moves every
  later action, also one at the same moment (`shiftAt`, `apply-holds.ts:24-27`).

`fit.ts`:

```ts
export interface SegmentLog { /* as today */ readonly actions?: readonly Pick<ActionRecord, 'path' | 'sample'>[] }
```

- A pure `fileNarrationWait(segment: DemoFileSegment)` gives the same `narrationWait` from the file alone, for `planLiveHolds` here (:73-76).
- `recordedContent` gets the wait. Its recorded end is `sample * 1000 / audio.sampleRate` of the action whose index in the path is the wait's
  plus 1. `sample` already counts from the content's start and holds the live holds (`src/engine/segment.ts:1589-1590`). It is the planned
  moment, not `started.sample`. When the wait is the last action, its end is the content's end. A log without that action is an `Error`, like
  a missing marker today.
- The freeze points of such a segment are the markers of `pointsUpTo(wait, holdPoints)` and the wait's end. The wait wins at the same moment.
- `judgeSegments` (:92): missing time is `waitDeficitMs(voice, recorded wait end)`. The rest (split, 3000 ms per point, `needs_rerecording`,
  `does_not_fit`) is today's code.
- `FreezeHold` (`src/narration/index.ts:48`) gets `readonly place?: 'narration_wait'`, set only for a freeze at a wait that has actions after it.
  `segmentLine` (`src/cli/import-voice.ts:87-91`) prints it. The assembly reads only `atContentMs` and `holdMs`.

The mix needs no change: `layPluginParts` cuts the plugin's sound at `atContentMs`, so the note after the wait starts after the freeze.

### 3.4 The change list: `src/metadata/diff.ts` (change)

```ts
export type ChangeEntity = /* as today */ | 'value';
export interface ChangeLine {
  /* as today */
  /** Of a `value` line: the value's name, the old one except for an added value. `id` is the parameter's. */
  readonly name?: string;
}
```

| Kind | Rule |
|---|---|
| Values | The member line `value names` (:78) goes. Each parameter's value lines follow its member lines, in the old list's order, then the added ones. Names that are unique on both sides are matched by name: another number is `changed`, with both numbers. The rest: same length and same position is `renamed`, with both names. Else `removed` and `added` |
| Elements | `label` is `renamed`, every other member one `changed` line. `description` is one of them and is prose |
| Plugin presets | After matching by ID: a removed and an added one whose file hash is the same, and no other removed or added one has that hash, become one `renamed` line. `id` is the new ID, `member` is `ID`, `from` and `to` are both IDs. It stands at the place of the new ID |
| Patterns | One `changed` line per part: `events` (duration included) and `texts` |

- `formatLine` (:246): `value changed: <parameter>: "<name>" <old number> -> <new number>`; `value renamed: <parameter>: "<old>" -> "<new>"`;
  `value added: <parameter>: "<name>" <number>`.
- A parameter list in which exactly one name moved to another number and another name took its place gives two `changed` lines. That is right:
  both numbers mean something else now.
- `metadata` prints the same lines (:180), so its text changes for these four kinds.

### 3.5 Uses of changed entries: `src/metadata/changed-uses.ts` (new), pure

```ts
export interface ChangedUse {
  readonly segmentId: string; readonly pointer: string; readonly line: ChangeLine;
  /** `change` counts for the verdict; `to_read` is prose. */
  readonly weight: 'change' | 'to_read';
}
export function isProse(line: ChangeLine): boolean;                                                   // FR-034, with `covered`
export function changedUses(demo: DemoFile, lines: readonly ChangeLine[], old: Snapshot): readonly ChangedUse[];
/** One entry per changed default (FR-026). */
export function changedDefaults(lines: readonly ChangeLine[]): readonly ChangeLine[];
```

- Where a segment names an entry: `parameterId` of a set, a ramp, a sweep and an `entry` parameter; `presetId` of `load_preset` and `entry`;
  `patternId`; `elementId` of `presentation` and of `entry.panels`. For `to_read` also `pageId`, `featureIds` and `references` with a `catalog`
  member.
- A use of a removed or renamed parameter or plugin preset is matched by its **old** ID, because the file was written for the old plugin. So
  for these lines both IDs are compared.
- A value line counts for a number within 1e-6 of the value's `normalizedValue` in the old snapshot. Only `set_parameter.value` without a ramp
  and an `entry` parameter's `value` are such numbers; ramps and sweeps are refused on stepped parameters.
- Order: by segment, by pointer in file order, then by the order of the lines.

### 3.6 Commands

**`src/cli/catalog-diff.ts`** (new):

```ts
export async function catalogDiffCommand(args: readonly string[], io: CliIo): Promise<ExitCode>;
```

1. `parseCommand('catalog-diff', args)`: two positional files, `--demo` repeatable. `CATALOG_DIFF_USAGE` in `src/cli/usage.ts`. It becomes an
   `OwnCommand` in `src/cli/run.ts:33` and a line of `HELP_TEXT`.
2. Both files through `readOldSnapshot` (`src/metadata/diff.ts:32`). A refused one: `krate-demo catalog-diff: <file>: <reason>`, exit 1. Two
   plugin IDs: exit 1. An old version that is higher: a warning on standard error. For the comparison `compareVersions` moves from
   `src/validator/semantic-identity.ts:15` into an exported function of the same file.
3. `formatChanges(diffSnapshots(old, next))`, then one note per changed default: `note: the default of <id> changed; every segment starts from
   the default state, also one that does not name it`.
4. For each demo file: read it, take `run-configuration.json` beside it, call `validateDemo`. The context is built by a new
   `contextOf(snapshot, sha256, runConfiguration)` in `src/cli/validation-inputs.ts`, which `readInputs` (:112) also uses; the plugin build is
   `snapshot.build`. `runConfigurationOf` moves there from `src/cli/validate.ts:26` unchanged.
5. The verdict line `<file>: invalid | uses changes | valid`, then the indented findings and uses. Prose lines start with `to read`. With equal
   versions a `uses changes` line ends with `; both snapshots have version <v>, so pluginVersion cannot confirm this build`.
6. Exit 0 or 1 (FR-027). A demo file that cannot be read: its reason, exit 1, and the next file is still judged.

It takes no lock, opens no project and writes nothing.

**`src/cli/metadata.ts`** (change): `writeFilesAtomic` (:66) takes `data: string | Uint8Array`. When `readOldSnapshot(oldBytes)` is `ok` and its
`plugin.version` differs, `metadata/plugin-metadata.previous.json` with `oldBytes` is the first file of the same call (:184-187), so a failed
write leaves all as they were in the usual case (its limits are those of today's two files). The line `previous snapshot:
metadata/plugin-metadata.previous.json` follows the change list. `PREVIOUS_SNAPSHOT_PATH` is a constant in this file, not a kind.

**`export-pack --changes-from`**: `src/authoring/change-report.ts` (new) builds the document of section 4.3 from `diffSnapshots`.
`exportPack` (`src/authoring/export.ts:64`) gets `changesFrom?: string` and reads it after `readPluginBuild` and before anything is built. A
refused snapshot or another plugin is a `PackError` with the new code `E_CHANGES_FROM`. `buildPackWithSizes` gets the finished bytes as
`changes?: Uint8Array` and puts `changes.json` after `catalog.json`. The document is validated in memory first; a failure there is a defect.

**Examples**, `src/authoring/examples.ts`:

- `TYPE_NAME = /^type-([a-z_]+)\.json$/` beside `ACTION_NAME` and `WALKTHROUGH_NAME` (:22, :24). `nameProblems` refuses an ID that is not one of the
  seven new types. `contentProblems` refuses a `demoType` that differs from the name, and an in-depth example without
  `hasUsedNarrationWait` in any segment; each problem names the file.
- `typesWithoutExample(examples)` gives the new types without a file. `ExportPackResult` gets that list, and the command prints
  `no example for: <types>` when it is not empty. No type example is ever required.

**`export`, `status`:** sections 3.9 and 3.10.

### 3.7 The canvas: `src/assembly/layout.ts` (new), pure

```ts
export interface RoleLimits { readonly size: number; readonly maxCharacters: number; readonly maxLines: number }
export interface CanvasLayout {
  readonly upright: boolean;
  /** Canvas pixels for one pixel of the design: height / 1080 on a wide canvas, width / 1080 on an upright one. */
  readonly scale: number;
  readonly roles: Readonly<Record<TextRole, RoleLimits>>;                                    // sizes in design pixels
  /** The picture, and the middles of the two text bands for a recording of this size; canvas pixels. */
  places(video: Size): { readonly picture: Placement; readonly sectionTitleY: number; readonly subtitleY: number };
}
export function layoutOf(canvas: Size): CanvasLayout;                                        // upright: width <= height
```

- **Wide:** today's values. `TEXT_ROLES` moves here from `constants.ts:34`, `MIDDLE_Y`, `SECTION_TITLE_Y`, `SUBTITLE_Y` from `text.ts:10-12`, and
  `places` calls `placePicture` (`timeline.ts:26`), whose arithmetic is not touched.
- **Upright**, design width 1080: bands of 240 and 160. The picture's area is the whole width × (height - 400 × scale). One function
  `fitWhole(video, area)` holds P15's rule (whole, own proportions, half steps when enlarged, `nearestEven` sizes); `placePicture` uses it with its
  own area, value for value. The block's top is `evenAtOrBelow((height - 400 × scale - picture height) / 2)`.
- The space above the title band and the space below the subtitle band are equal, or the lower one is 2 px larger (the even rounding of the top).
- The places for the editor sizes of P15 SC-010, computed for this plan from the rule with the rounding of `src/assembly/timeline.ts:18-19`. The
  test holds this table as literals (SC-018):

  | Editor | on 1080 × 1920 | above / below | on 1080 × 1080 | above / below |
  |---|---|---|---|---|
  | 960 × 600 | 960 × 600 at (60, 700) | 460 / 460 | 960 × 600 at (60, 280) | 40 / 40 |
  | 1100 × 760 | 1080 × 746 at (0, 626) | 386 / 388 | 984 × 680 at (48, 240) | 0 / 0 |
  | 1280 × 800 | 1080 × 674 at (0, 662) | 422 / 424 | 1080 × 674 at (0, 242) | 2 / 4 |
  | 940 × 608 | 940 × 608 at (70, 696) | 456 / 456 | 940 × 608 at (70, 276) | 36 / 36 |
  | 800 × 1035 | 800 × 1034 at (140, 482) | 242 / 244 | 526 × 680 at (276, 240) | 0 / 0 |
  | 1000 × 830 | 1000 × 830 at (40, 584) | 344 / 346 | 820 × 680 at (130, 240) | 0 / 0 |

- The section title's middle is 120 px above the picture and the subtitle's 80 px below it, the middles of the two bands.
- None of these sizes is enlarged. A 500 × 300 recording is: 2 times on both canvases, 1000 × 600 at (40, 700) and at (40, 280).
- Five title lines of 48 are 240 high and three subtitle lines 144, so both fit their bands.

Users of the layout:

| Function | Change |
|---|---|
| `makeCues(text, startMs, endMs)` (`cues.ts:31`) | Fourth argument `limits: RoleLimits`, passed by `layCues` (`build.ts:35`) |
| `layTexts` (`text.ts:39`) | Roles, scale and heights from the layout. A section title and a subtitle take the places of their segment's recording |
| `pictureOf` (`timeline.ts:59`) | `layoutOf(size).places(videoSize).picture`; the preview's step (:68) stays, its canvas is always wide |

`Format` and `AssemblyInput` (`src/assembly/index.ts:11`, :66):

```ts
export interface Format extends Size { /* as today */ readonly editList?: false }
export interface AssemblyInput { /* as today */ readonly publishing?: { readonly audioBitRate: number } }
```

`formatOf` (`build.ts:27`) writes the preset's bit rate and `editList: false` exactly when `publishing` is there. The default export and the
preview write neither, so their texts stay (SC-019).

### 3.8 Render, check, thumbnail

**No edit list**, only when `format.editList === false`:

| Where | Added |
|---|---|
| `prepareAudio`, the encode (`audio.ts:218`) | `-af atrim=start_sample=1024,asetpts=N/SR/TB` |
| `renderArguments` (`graph.ts:88`) | `-bsf:a setts=duration=min(DURATION\,<n>-PTS)` with `n = audio.totalSamples - 1024`; `-use_editlist 0`; `-movflags +faststart+negative_cts_offsets` instead of `+faststart` |
| `checkVideo` (`check.ts:105`) | `the number of edit lists` is 0; `the index` is before the media data |

1024 is `AAC_PRIMING_SAMPLES` in `constants.ts`. The true peak and the loudness are measured on the file that is delivered, as today.

**`src/assembly/mp4-boxes.ts`** (new): FFmpeg's tools do not report either fact, so a small reader does.

```ts
export interface Mp4Facts { readonly editLists: number; readonly indexBeforeMedia: boolean }
/** Reads the top-level box headers by position and `moov` into memory. Rejects with AssemblyError `check_failed`. */
export function readMp4Facts(file: string): Promise<Mp4Facts>;
```

It handles 32-bit sizes, 64-bit sizes and size 0 (to the end), walks `moov/trak/edts/elst`, and refuses a box that is longer than its parent or a
`moov` over 64 MiB.

**`src/assembly/thumbnail.ts`** (new):

```ts
export interface ThumbnailPlan {
  readonly source: NamedFile; readonly sourceFrameRate: number; readonly sourceFrame: number; readonly canvas: Size;
  readonly placement: Placement; readonly title: DrawnText | null; readonly background: string; readonly font: string;
}
export function planThumbnail(input: AssemblyInput): ThumbnailPlan;                                   // pure
export interface ThumbnailJob extends Omit<RenderJob, 'assemblyPath' | 'onProgress'> { readonly plan: ThumbnailPlan }
export function renderThumbnail(job: ThumbnailJob, deps: RenderDeps): Promise<void>;
```

- **Frame:** the segment with the largest `contentMs` of the fit, the first of equals. The source frame is
  `frameAt(startMs + contentMs / 2, frameRate)`, limited to the content's last frame. `startMs` and the limit are those of `pictureOf`; the common
  arithmetic becomes one exported function there.
- **Title:** cleaned, in the top quarter, centred. Sizes 96 (24 characters) and 64 (36) for each 1080 px of height on a wide canvas, 72 (18) and
  48 (27) for each 1080 px of width on an upright one. The number of lines is the quarter's height divided by the size, rounded down: 2 and 4 on
  1920 × 1080, 6 and 10 on 1080 × 1920, 3 and 5 on 1080 × 1080. 128 characters fit at the smaller size everywhere (at least 135 places).
- **Picture:** `fitWhole` in the lower three quarters, centred there.
- **Call**, in `render/.work`, through the same `RunTool` with the same stall and stop rules. The graph goes into `graph.txt`, the title into
  `text.ass` by `assText` with frames 0 to 1 at the recording's rate; `assText` takes `Pick<Assembly, 'format' | 'font' | 'texts'>` with only the
  members of `format` that it reads:

```
[0:v]fps=<R>:start_time=0:round=near,trim=start_frame=<N>:end_frame=<N+1>,setpts=0,
 scale=<w>:<h>:flags=lanczos:in_color_matrix=bt601:in_range=tv:out_color_matrix=bt601:out_range=tv,format=yuv420p,
 pad=<W>:<H>:<x>:<y>:color=0x141414,setsar=1,ass=filename=text.ass,
 scale=in_range=tv:out_range=pc:in_color_matrix=bt601:out_color_matrix=bt601,format=yuvj420p[v]
arguments after the input: -/filter_complex graph.txt -map [v] -frames:v 1 -c:v mjpeg -q:v 2 -f image2 -update 1 thumbnail.jpg
```

  A JPEG is BT.601 with full range by convention, so the colours stay in the recording's matrix. No text reaches the command line.
- **Check:** ffprobe with `-f image2` reads one stream `mjpeg` with the canvas size, and a decode with `-xerror` ends with 0 and no text. Before and
  after, `requireInputs` compares the recording's hash. Then the file is renamed to `outputPath`.
- `VideoCompositor` (`index.ts:121`) gets `planThumbnail` and `renderThumbnail`, so `export` uses one seam for all renders.
- `requireInputs`, `changeFiles` and the `ffmpeg` helper of `render.ts` move to `src/assembly/work-folder.ts`; `render.ts` and `thumbnail.ts` import
  them.

### 3.9 Presets: `src/assembly/publishing.ts` (new) and the commands

```ts
export interface PublishingPreset {
  readonly schemaVersion: 1; readonly id: string; readonly destination: string;
  readonly output: EffectiveSettings['output']; readonly aspectRatio: '16:9' | '9:16' | '1:1';
  readonly audioBitRate: 128000 | 256000 | 384000; readonly targetLufs: number; readonly truePeakDbtp: number;
  readonly maxDurationMs: number;
  readonly source: { readonly urls: readonly string[]; readonly readOn: string; readonly note?: string };
}
export type PresetRead = { readonly ok: true; readonly preset: PublishingPreset }
  | { readonly ok: false; readonly file: string; readonly pointer: string; readonly message: string };
export const DEFAULT_PUBLISHING_DIR: string;                                        // from import.meta.url
/** The IDs are the `<id>.json` names of the folder, in ordinal order. */
export function presetIds(dir: string): readonly string[];
export function readPreset(dir: string, id: string): PresetRead;                    // JSON, version, schema, `id` equals the name
export function publishedSettings(project: EffectiveSettings, preset: PublishingPreset): EffectiveSettings;
/** One entry for each member that the user's file sets and the preset sets too, also when both values are equal (FR-044). */
export function replacedMembers(file: RenderConfigurationFile, preset: PublishingPreset):
  readonly { readonly member: string; readonly project: string; readonly preset: string }[];
export function publishedStale(key: string, recorded: RecordedAssembly, now: EffectiveSettings, audioBitRate: number):
  readonly StaleArtifact[];
```

- An ID is only used in a path after it was found in `presetIds`, so no user text reaches the file system.
- `AssemblyCommandDeps` (`src/cli/assembly-inputs.ts:44`) gets `publishingDir?: string`. `statusCommand(args, io, deps: StatusDeps = {})` gets the
  same member. `runCli` passes neither.
- `parseCommand` (`usage.ts:113`): `export` leaves the common branch and takes `--preset <id>` once. `EXPORT_USAGE` becomes
  `Usage: krate-demo export <projectDir> [--preset <id>]`.
- `withAssemblyProject` reads the preset between parsing and the lock, and `ReadyProject` gets `readonly preset?: PublishingPreset` and
  `readonly configuration: RenderConfigurationFile`. With a preset, `ready.settings` is already `publishedSettings(...)`. Unknown ID: exit 2, with one
  line per preset, `<id>: <destination>`. `underLock` also removes `PUBLISH_WORK_DIR = 'publish/.work'` at start and end when a preset is given.
- `src/cli/export.ts` keeps `exportVideo` for the default path. `src/cli/export-preset.ts` (new) holds steps 4 to 11 of section 2.1.
  The common parts, the refusals and the narration track, become two functions that both use.
- **Length:** `frameAt(openingTitleMs + fit.durationMs + closingCardMs, frameRate) * 1000 / frameRate > maxDurationMs` refuses with:
  `the video is <a> s long (cards <b> s), <destination> takes at most <c> s; nothing was rendered`. This equals `totalFrames` of the assembly, which
  is laid by the same rounding (`layPieces`, `timeline.ts:120`).
- **Moves:** one function in `export-preset.ts`, `replacePublished(files, fs, record)`. Every rename is `renameWithRetry` (`src/project/manifest.ts:265`),
  which gives up after five tries, 50 ms apart.
  1. Each earlier file that exists goes to `publish/.work/previous/`: `video.mp4`, `thumbnail.jpg`, `subtitles.srt`, `assembly.json`. The video is
     first, because a player that still has the last export open is the likeliest reason for `EPERM`, `EACCES` or `EBUSY`. Then nothing
     has changed yet.
  2. The four new files go into `publish/<id>/`.
  3. `record` is `pm.record` for the four, in the order of `kinds.ts`.

  When a rename, or the first `record`, fails, the new files that are already in place are removed and the earlier ones are moved back. The
  manifest has not been written then, so files and entries are as before (FR-047). The error is `write_failed`, exit 4; it names the file and says
  that another program may have it open. An earlier file that cannot be moved back either is named in the same message.
- A later `record` that fails, or a process that ends in between, leaves a hash that differs or a file that is missing. `status` shows it, and the
  next export makes all four again. Any other file in `publish/<id>/` is never touched.

**`src/project/kinds.ts`** (change). Four kinds after `final-video`, one new `KeyDomain` `'publishing-preset'`:

| Kind | Path |
|---|---|
| `published-assembly` | `publish/<key>/assembly.json` |
| `published-subtitles` | `publish/<key>/subtitles.srt` |
| `published-thumbnail` | `publish/<key>/thumbnail.jpg` |
| `published-video` | `publish/<key>/video.mp4` |

All four rows have the same `inputs`, one constant: `part('titles')`, `part('timeline')`, `part('narration')`, `set('execution-log')`,
`set('screen-recording')`, `set('plugin-audio')`, `whole('narration-track')`; `replay: false`. `whole(...)` of `published-assembly` is not an input of the
others, so that they become stale together (DS10).

**`src/project/status.ts:112`** (change): a `switch` over the key domain. `publishing-preset` implies no key, so nothing is `not-recorded`.

**`src/cli/status.ts`** (change):

- For each recorded `published-assembly`: `readPreset`, then `publishedStale` with the effective settings of now and the preset's bit rate. An
  assembly of another version or one that cannot be read makes the other three stale with this reason.
- `StaleArtifact` (`index.ts:112`) gets the four kinds and `readonly key?: string`. `withStale` compares kind **and** key.
- For the four new kinds `modified` and `missing` win over a changed setting. The three kinds of the default export keep today's rule.
- A preset that cannot be read: one line, `the settings of publish/<id>/ were not checked: <file> at <pointer>: <message>`, through a list in
  `formatStatus` (`src/cli/format-status.ts`) beside its one `settingsNotChecked`. The other lines are printed as always.

### 3.10 Documents

- **`authoring/FORMAT.md`**: the `demoType` row (:146) and a new table of types and ranges below the field reference; `### wait` (:336) with the
  member, its meaning word for word as in FR-010 and a short example; "Capture markers and narration" (:1363) with the hold rule of the wait; the rule
  table (:1406), four rows from the registry.
- **`authoring/AUTHORING.md`**, `## Demo types` (:130):
  - The general part is plain paragraphs before the first `###`, because `demoTypeProblems` of `authoring-doc.test.ts` reads every `###` of this
    chapter as a template. It gets "Talk, then listen" and the one explanation of "a change that a viewer can see": the text of the two long
    points of today's request (`GUIDE.md`, "What to ask for").
  - One section per new type replaces "Not yet templated" (:152). Each has the type value, the range, the audience, numbered steps whose names are
    in code form at the start of the step, and an outline for `example_synth` as a list of segment IDs.
  - **The demands that leave the request** (FR-005) become one fixed sentence: "This type needs a page or control shown, at least two different
    parameters changed, and at least two changes that a viewer can see." It stands in the sections of `short_feature_walkthrough`,
    `full_feature_walkthrough`, `feature_deep_dive` and `sound_design_tutorial`. In `feature_update` it starts with "When the new thing is a
    parameter, this type needs". The sections of `product_overview`, `preset_showcase` and `promotional_clip` do not have it.
  - So the existing section "Short feature walkthrough" (:135-153) is edited too. It has none of these demands today. It gets the sentence and its
    range, and its worked outline says which page is shown before `filter.cutoff` and `osc.wave` change.
- **`authoring/AUTHORING.md`**, `## Reading catalog.json`: the rows for `demoTypes` and its members. A new `### Reading changes.json` says that the
  manual explains a change, not this file.
- **`GUIDE.md`**: step 3 (:223) with the table of eight types; the request (:394) with an empty field `Video type:`; the text on visible changes says
  for which types it matters; two new sections, "After an update of the plugin" (the six steps of FR-033 and its two statements) and "Publish for a
  destination" (everything FR-052 lists); the command list; "What the application never does" stays true as it is.
- The new request, which T22 uses character for character:

```text
# Request

Write one demo file for the plugin of the attached authoring pack, from the pack and the attached manual.

Video type:
Approximate duration:
Audience:
Tone:
Depth:
Musical style:

The file must follow the section of AUTHORING.md for this video type. It must also have both of these:

- demoType, with the video type given above.
- provenance, with manualUrl <manual URL>, manualSha256 <manual SHA-256> and your own model name as model.
```

### 3.11 Error model

| Case | Printed | Exit |
|---|---|---|
| Wrong command line, unknown preset ID | the problem and the usage, or the list of presets | 2 |
| `catalog-diff`: snapshot refused, another plugin, a demo file not `valid` or not readable | file and reason | 1 |
| `export-pack --changes-from`: snapshot refused or of another plugin | `E_CHANGES_FROM: <file>: <reason>`, nothing written | 1 |
| Preset file broken or of another version | `publishing/<id>.json at <pointer>: <message>`, nothing written | 1 |
| Video too long for the preset | both lengths and the cards' share, FFmpeg not started | 1 |
| Recording, voice or readiness refusal, `render-configuration.json` broken | as today | 1, 2 |
| Thumbnail or video fails its check, FFmpeg fails or stalls, a file cannot be written | the existing `AssemblyError` codes `check_failed`, `tool_failed`, `stalled`, `write_failed` | 4 |
| A file of `publish/<id>/` cannot be replaced, for example a video that is open in a player | `write_failed` with the file's name; the earlier four files and their entries stay | 4 |
| Stopped | `stopped`; the earlier four files and their entries stay | 5 |
| Another command holds the project | the lock line of today | 6 |

No new `AssemblyErrorCode`. The length refusal is a printed line and `return 1`, like the readiness refusals.

---

## 4. Contracts

All schemas are JSON Schema 2020-12, checked with the strict Ajv instance of each area. In every reader the version comes before the schema.

| Contract | Version | Change | Read by |
|---|---|---|---|
| `contracts/demo-file/demo-file.schema.json` | 1 | :15 the eight values; `wait` gets `"untilNarrationEnds": { "const": true }`, optional | the validator |
| `contracts/validation-report/` | 1 | four more rule IDs in reports; no schema edit, no file there lists the rules one by one | as today |
| `contracts/catalog/catalog.schema.json` | 1 | optional `demoTypes`, always written; `complete.ts` compares it with the tables | the pack's contract check |
| `contracts/catalog/change-report.schema.json` | 1, new | section 4.3 | the exporter before it writes; `EV/trial.mjs` with `readVersioned(file, { version: 1, what: 'change report' })` |
| `contracts/assembly/publishing-preset.schema.json` | 1, new | section 4.1 | `readPreset`: `export`, `status`, and lane E22 through `loadApp` |
| `contracts/assembly/assembly.schema.json` | 1 | section 4.2 | `readAssembly`, `requireAssembly` |
| `contracts/project/project.schema.json` | 1 | :20-22 the four kinds in `kind` and `keyedKind` | the project manager |

**The demo-file change is one commit** with `FORMAT.md`, the rule rows and the type table (FR-071). In that same step these must still validate as
before: every file in `authoring/examples/` and `tests/fixtures/`, and the two trial files of SC-003. `render-configuration.schema.json`, the host
protocol, the capture record, the execution log and the narration contracts do not change.

### 4.1 `publishing-preset.schema.json` (fragment)

```json
{
  "$id": "urn:krate-demo:publishing-preset:v1", "type": "object", "additionalProperties": false,
  "required": ["schemaVersion", "id", "destination", "output", "aspectRatio", "audioBitRate", "targetLufs", "truePeakDbtp", "maxDurationMs", "source"],
  "properties": {
    "schemaVersion": { "const": 1 },
    "id": { "type": "string", "pattern": "^[a-z0-9]+(?:-[a-z0-9]+)*$", "maxLength": 48 },
    "audioBitRate": { "enum": [128000, 256000, 384000] },
    "targetLufs": { "$ref": "urn:krate-demo:render-configuration:v1#/properties/targetLufs" },
    "maxDurationMs": { "type": "integer", "minimum": 1000 },
    "source": { "type": "object", "additionalProperties": false, "required": ["urls", "readOn"],
      "properties": { "urls": { "type": "array", "items": { "type": "string", "pattern": "^https://" } },
        "readOn": { "type": "string", "pattern": "^[0-9]{4}-[0-9]{2}-[0-9]{2}$" }, "note": { "type": "string", "minLength": 1 } } }
  },
  "oneOf": [ "one branch per shape: aspectRatio const and the enum of its sizes" ]
}
```

`src/assembly/schemas.ts` gets the file in `SCHEMA_FILES` (:20), the ID in `AssemblySchemaId` (:14) and `publishingPresetProblem(value)`, modelled on
`renderConfigurationProblem` (:82). Its messages for the `oneOf` name the shape and the allowed sizes.

### 4.2 `assembly.schema.json`

- `format.audioBitRate` (:62): `{ "enum": [128000, 256000, 384000] }`. `format.editList`: `{ "const": false }`, optional.
- `settings.output.size` (:232): an own `enum` of the three wide sizes and the two upright ones, in place of the `$ref`.

An older build refuses such an assembly, as the closed schema asks. An old assembly stays valid.

### 4.3 `change-report.schema.json`

```json
{ "schemaVersion": 1, "pluginId": "example_synth",
  "from": { "pluginVersion": "1.0.0.0", "snapshotSha256": "…" }, "to": { "pluginVersion": "1.1.0.0", "snapshotSha256": "…" },
  "changes": [ { "entity": "parameter", "change": "added", "id": "filter.drive" },
               { "entity": "value", "change": "renamed", "id": "osc.wave", "name": "Saw", "from": "Saw", "to": "Sawtooth" } ] }
```

`changes` holds the `ChangeLine`s of `diffSnapshots` as they are, closed, with the enums of the type. No path is in it. A `schema` line cannot occur,
because a refused snapshot stops the command first.

---

## 5. Dependencies

No new npm package, tool or SDK class.

| Item | Version | Use | Verified against |
|---|---|---|---|
| Node.js | `^24.12.0` (`package.json`) | `util.parseArgs`, `node:fs` | https://nodejs.org/docs/latest-v24.x/api/util.html, as cited and measured in `src/cli/usage.ts:7-9` |
| ajv | 8.20.0, the only runtime dependency | the two new schemas, same strict `Ajv2020` | vendored use in `src/assembly/schemas.ts:6`, :30-42; docs https://ajv.js.org were not opened for this plan |
| FFmpeg, ffprobe | 9.1 or newer, as the guide asks | `-use_editlist`, `negative_cts_offsets`, `faststart` | https://ffmpeg.org/ffmpeg-formats.html and `ffmpeg -h muxer=mp4` |
| | | bitstream filter `setts` (`duration`, `PTS`, `DURATION`) | https://ffmpeg.org/ffmpeg-bitstream-filters.html and `ffmpeg -h bsf=setts` |
| | | `atrim=start_sample`, encoder `mjpeg`, muxer `image2 -update` | `ffmpeg -h filter=atrim`, `-h encoder=mjpeg`, `-h muxer=image2` (9.1) |
| typescript, eslint, vitest | 6.0.3, 10.17.0, 5.1.2 | as today | `package.json` |

The MP4 box reader is about 60 lines of `node:fs`. A package for it would be a runtime dependency for two facts.

---

## 6. Safety design

- **Plugins.** No gate test and no FFmpeg test loads one. Lanes B22 and L22 load Profundum by its full path from
  `build/krate-demo-probes/VST3/Release/`, after a check that both install switches of that tree are OFF. `init` refuses a system VST3 folder.
- **Settings.** The host starts of the lanes go through `metadata` and `run`, which give every session a settings folder of its own. The user's zoom,
  plugin presets and update state are not read or written.
- **No network call by the editor.** An empty settings folder alone makes Profundum's editor look for an update on the network: it calls
  `checkForUpdate(false)` when it opens (`plugins/profundum/src/controller/controller.cpp:1002`), and without a stored date the check runs
  (`plugins/shared/src/update/update_checker.cpp:35-45`, :253-260). So every project that a lane makes (B22, T22, L22) carries the update-state seed
  before its first host start, and the script refuses with exit 2 when the seed is missing (section 10, "The run configuration").
- **Files.** `catalog-diff` writes nothing. `export --preset` writes to `render/.work`, `publish/.work`, `publish/<id>/`, `media/narration.wav` and
  `project.json`. `metadata` writes one more file beside the snapshot. Tests use `useTempDir` folders of their own.
- **No unvalidated replay.** Nothing here adds a way to `run`. `uses changes` is information and opens or closes no gate.
- **Notes and the host on an abort.** Recording is not changed. A narration wait adds time only where every earlier note has ended
  (`narration_wait_not_quiet` is an error), so no note is held longer.
- **Stopping a render.** The existing `RunTool`: stall limit, kill on a stop, no FFmpeg left before the work folder goes.
- **What never runs in a test:** a plugin, a host, a plugin bundle build, an install, pluginval, a desktop recording, an LLM, a network call; nothing
  writes to a system plug-in folder, `C:/ProgramData/Krate Audio`, the user's voice folder or a kept project.
- **Privacy.** Lane records replace the user's folders in every line with P16's `redactor`.
- **Positions.** The new coordinates (layout, thumbnail) exist only in the assembly and in FFmpeg's graph.

---

## 7. Test plan

Lane "orchestrator" is the gate: `npx vitest run` and `npm run test:contracts`. There is no native, tooling or C++ lane, so no executable and no Catch2 tag.

### 7.1 Helpers and phase-base fixtures

- `tests/helpers/assembly-project.ts`: `makeRecording` converts `actions[].sample` with the ratio of the two rates, and its comment is corrected
  (C6). `RecordingOptions.actions` of `narration-project.ts` already gives a segment its actions.
- `tests/helpers/fake-ffmpeg.ts`: the call kinds `thumbnail`, `thumbnail probe` and `thumbnail decode`. For `editList: false` the rendered file is a
  small real box structure (`ftyp`, `moov`, `mdat`), and the fake refuses a render that lacks one of the three arguments of section 3.8.
- `tests/helpers/old-hold-plan.ts`: a copy of `planLiveHolds` and `judgeSegments` as they are at the phase base (SC-008).
- `tests/helpers/type-demos.ts`: a valid file of a chosen type and run duration for `example_synth`.
- **Rule fixtures.** `validator-rules.test.ts` asks for a folder `tests/fixtures/demo-files/rules/<ruleId>/` for every row of `RULES`. The four new rules
  get theirs with their rows: `accept.json`, `reject.json` and `expect.json` with the path of section 3.1. None needs a context, so there is no
  `context.json` and `needsContext` is false. Each `accept.json` declares the type or has the narration wait that its rule judges, so it is not
  accepted for want of one. The finding's `value` is the member at its path, as SC-006 of P7 asks.
- **Written by phase-base code before the first change** and never again:

  | File | Script | Content |
  |---|---|---|
  | `tests/fixtures/validation/phase22-base-findings.json` (SC-003) | `EV/write-base-findings.mjs` | One row per demo file: path, the context its own test uses, the list of (rule, path, severity) |
  | `tests/fixtures/assembly/default-export/` (SC-019) | `EV/write-default-export.mjs` | The assembly and subtitle texts, and the phase base's commit |
  | `tests/fixtures/assembly/default-export/render-configuration.schema.json` (SC-036) | the same | The bytes of `contracts/assembly/render-configuration.schema.json` from `git show <phase base>:<path>` |

  Both scripts refuse to run when `git diff --quiet <phase base> -- apps/krate-demo/src` is not clean.
- **The findings fixture is a closed list.** The script takes the files once from `git ls-tree -r --name-only <phase base>` of `authoring/examples/` and
  `tests/fixtures/` and adds the two trial files. This phase adds demo files to the same folders. They have no row and need none: phase-base code
  refuses their types, and other tests judge them (SC-002, SC-004, SC-006, `validator-rules.test.ts`).

### 7.2 Success criteria

Unit tests are under `tests/unit/`, contract cases under `contracts/`, opt-in cases under `tests/assembly-real/`.

| SC | File: case | How it asserts |
|---|---|---|
| 001 | `demo-types.test.ts`: "one table, six places" | Parses the enum, `buildCatalog`, the three documents' tables; compares with `DEMO_TYPES`. Each parser is also run on a planted wrong text and must fail. The case for `GUIDE.md` is added in step 12 |
| 002 | `demo-types.test.ts`: "shortest, longest, 1 ms outside" | `it.each` over the types, `validateDemo`, exact finding; the five extra files of the row |
| 003 | `existing-findings.test.ts` | Goes over the rows of the fixture, not over the disk. Each file must still exist and give the same (rule, path, severity) list. A file without a row is ignored. The fixture has rows for all of the row's sources, among them the two trial files |
| 004 | `authoring-examples-types.test.ts` | 0 / 0 / 0, range, the content rules per type, the changelog sentence found under its version heading |
| 005 | `authoring-examples.test.ts`: "type names" | Planted trees; the refusal names the file; the printed line |
| 006 | `authoring-type-templates.test.ts` | Step names from the numbered steps; the outline files in `tests/fixtures/authoring/types/`; the outlines' IDs equal the section's list. Validated with `presentationContext()` (`tests/helpers/demo-files.ts`), because five types show a page |
| 007 | `narration-wait-plan.test.ts`: "five voices" | Table of voice and added time; every later action compared with the unheld compile |
| 007 | `narration-wait-plan.test.ts`: "the flag alone changes nothing" (FR-011) | The same segment with and without `untilNarrationEnds`, no voice: the resolved segments are equal but for the flag, the compiled ones equal |
| 008 | `narration-wait-plan.test.ts`: "1000 random segments" (two cases) | Seeded generator of `random-fit.ts`'s kind, with markers at the wait's end and actions at the last moment; the second case `toEqual` the kept copy |
| 008 | `narration-wait-plan.test.ts`: "a voice that is not current" (FR-016) | `it.each` over every voice state but `current`, on a segment with a narration wait and a long voice: `source: 'file'`, no hold |
| 009 | `narration-wait-fit.test.ts` | Logs with start sample 48 000, 44.1 kHz, a live hold, a late live action; freeze place in ms; held piece in `layPieces`; `layPluginParts` start |
| 009 | `narration-wait-fit.test.ts`: "the wait is the last action", "does not fit" (FR-015) | The wait as the last action: the freeze is at the content's end. A segment whose live plan is a misfit too: `does_not_fit`, no freeze |
| 010 | `narration-wait-rules.test.ts`: "not quiet", "too short" | Finding at the wait, message holds the path; estimate +0 and +1 ms |
| 011 | `metadata-diff.test.ts`: "each kind of change" | The exact list of lines and its text |
| 012 | `changed-uses.test.ts` (table rows), `catalog-diff-cli.test.ts` (five files, versions, note) | Exact uses with pointer; printed verdicts and exit codes |
| 012 | `catalog-diff-cli.test.ts`: "old snapshot newer than new", "usage" (FR-027) | The warning on standard error, the comparison as given, exit 0 without a demo file. One file, three files, an unknown option, `--demo` without a value: exit 2 with the usage line |
| 013 | `catalog-diff-cli.test.ts`: "a removed parameter" | `unknown_parameter`, both names, exit 1 |
| 014 | `plugin-update-project.test.ts` | `metadataCommand` with injected `MetadataDeps`, then `status` and `catalog-diff` |
| 015 | `catalog-diff-cli.test.ts`: "only reads", "refused snapshots" | `listTree` before and after; `runtimeImportGraph` reaches none of the four process modules |
| 016 | `authoring-changes.test.ts`; `contracts/catalog/catalog-contract.test.mjs` | `changes.json` lines equal the diff's; bytes of the three documents for two plugins; no path |
| 016 | `authoring-changes.test.ts`: "a refused old snapshot writes nothing" (FR-030) | `export-pack --changes-from` with a file that is no JSON, one of version 2, one with a broken shape and one of another plugin: exit 1, `E_CHANGES_FROM` with the reason, and `listTree` of the output's parent folder unchanged |
| 017 | `publishing-presets.test.ts`; `contracts/assembly/assembly-contract.test.mjs` | The five files against a table typed from FR-041; planted wrong files |
| 018 | `assembly-layout.test.ts` | All sizes of P15 SC-010 × five canvases; rectangles by arithmetic; cues joined |
| 018 | `assembly-layout.test.ts`: "upright places and roles" (FR-055, FR-056) | The table of section 3.7 and the enlarged 500 × 300 as literals: exact picture on both upright canvases. The title band is 240 px and ends at the picture's top, the subtitle band is 160 px and starts at its bottom, with the text middles 120 px above and 80 px below. The space above and below the block differs by 0 or 2 px. Opening title and closing lines are centred on the canvas in both directions. The four roles equal the literal table of FR-056 |
| 019 | `assembly-default-unchanged.test.ts` | Texts byte for byte with the file hashes replaced; two planted changes fail |
| 020 | `publishing-export.test.ts`, `publishing-status.test.ts` | Fake FFmpeg, presets in the temporary folder; one case per bullet |
| 020 | `publishing-export.test.ts`: "a file that cannot be replaced" (FR-047) | `it.each` over the eight renames of section 3.9 (four aside, four into place), each failing with `EPERM` through `RenderFs`, and over a first `record` that throws: exit 4, `write_failed` with the file's name, the bytes of the earlier four files and of `project.json` unchanged. The same on a first export: no published file is left |
| 020 | `publishing-export.test.ts`: "the same refusals" (FR-045) | A missing voice, a stale recording and a held lock, each for `export` and for `export --preset`: the same exit code and the same lines, no FFmpeg call |
| 020 | `publishing-export.test.ts`: "the default export leaves `publish/` alone" (FR-049) | A preset export, then a changed title and a default export: `listTree` of `publish/` with hashes is unchanged. A broken `publish/<id>/assembly.json` does not stop the default export |
| 021 | `publishing-export.test.ts`: "exactly as long, one frame more" | Calls of the fake are empty in the refused case |
| 022 | `guide-doc.test.ts` | Request equal to `EV/trial-rules.mjs`; preset table equal to `publishing/`; the word list of the row. `ROWS` gets the two new sections. "After an update of the plugin": its numbered steps name, in this order, `metadata`, `catalog-diff`, `--changes-from`, the pack with the old file and the output, `validate`, `run`; and the texts on stale recordings and on `pluginVersion`. "Publish for a destination": `export <projectDir> --preset <id>`, `publish/<id>/`, the four file names, that settings are replaced, the three ways out for a video that is too long, that a thumbnail cannot be chosen and where the user's own picture goes |
| 022 | `authoring-type-templates.test.ts`: "the demands" | The fixed sentence of section 3.10 is in the five sections that FR-005 names, in `feature_update` with its condition, and not in `product_overview`, `preset_showcase` and `promotional_clip`. The explanation of a visible change is there once, before the first template. Planted: the sentence removed from `short_feature_walkthrough`, and added to `preset_showcase`; both must fail |
| 033 | `narration-wait-rules.test.ts`: "missing in an in-depth file" | All eight types and no type; the report stays `valid`. The seven outlines of SC-006 have no `narration_wait_missing` |
| 034 | `plugin-update-project.test.ts`: "validate, run and status judge no change" | Exit codes; output of `status` with and without the previous snapshot |
| 035 | `metadata-command.test.ts`: "previous snapshot" | Bytes after a build of the same and of another version; no file where none was. The line `previous snapshot: metadata/plugin-metadata.previous.json` is printed exactly when the file was written (FR-028) |
| 036 | `publishing-export.test.ts`: "subtitles"; `assembly-default-unchanged.test.ts`: "render-configuration.schema.json" | `texts` without the role `subtitle`; planted member refused. The schema file has the bytes of the copy in `default-export/`; both are pinned to LF (section 8.1) |
| 023 | `assembly-real/presets.test.ts` | ffprobe, `readMp4Facts`, loudness, clicks; positive control with `-use_editlist 0` alone |
| 024 | `assembly-real/upright.test.ts` | Decoded frames, `changedPixels` with the limit of 8 |
| 025 | `assembly-real/thumbnail.test.ts` | Frame number drawn into the recording, edges, line boxes |
| 026 | `assembly-real/talk-then-listen.test.ts` | `readTone` at 3000 Hz in 10 ms windows against the assembly's gain curve |
| 031 | `EV/*.test.mjs` | Planted records, one fault each. Also: a run configuration without `sessionStartKeys` gives exit 2 and starts nothing (B22, T22, L22); a phase tree that is absent or has `KRATE_PRESENTATION_API` not ON gives exit 2 (B22); the changed copy of a snapshot gives exactly the four lines that the spec's rules of T22 name; a `changes.json` of version 2 is refused |
| 032 | `EV/records/examples-review.md` | Read by the compliance reviewer |
| 027, 028, 029 | lanes T22, E22, L22 | section 10 |
| 030 | CI | `orchestrator-windows` and `native-windows` of `demo-ci.yml` |

Further cases that no SC names: `assembly-mp4-boxes.test.ts` (64-bit sizes, size 0, a cut file, an `elst` in the second track),
`assembly-thumbnail.test.ts` (frame choice, equal lengths, both title sizes, an empty title), `assembly-graph.test.ts` and `assembly-check.test.ts` (the
arguments and the two new facts).

### 7.3 Functional requirements

| FR | Proven by |
|---|---|
| 001, 002, 004 | SC-001, SC-002 |
| 003 | SC-002 |
| 005, 006 | SC-006, SC-022, SC-027 |
| 007 | SC-004, SC-032 |
| 008 | SC-005 |
| 009 | SC-001, SC-022, SC-027 |
| 010, 012 | SC-010; `contracts/demo-file` cases: `true` accepted, `false` and a string refused |
| 011 | SC-007, with "the flag alone changes nothing" |
| 016 | SC-008, "a voice that is not current" |
| 017 | SC-008, SC-019 |
| 013, 014 | SC-007, SC-008; `narration-wait-plan.test.ts`: the last segment, two waits, a marker at the wait's end |
| 015 | SC-009, with "the wait is the last action" and "does not fit"; SC-026 |
| 018 | SC-009; `run-cli.test.ts`, the dry run's hold line (`at the end of a wait`); `import-voice-cli.test.ts` (`at the narration wait`) |
| 003, 012, 019 | also `validator-rules.test.ts` with the four fixture folders of section 7.1 |
| 019 | SC-033 |
| 020, 021, 023 | SC-011, SC-013, SC-015; `catalog-diff-cli.test.ts`: a `run-configuration.json` beside the file changes the result |
| 027 | SC-012 to SC-015; `catalog-diff-cli.test.ts`: "old snapshot newer than new", "usage" |
| 022 | SC-011 |
| 024, 025, 026, 034 | SC-012 |
| 028 | SC-014, SC-035 |
| 029, 035 | SC-034 |
| 030 | SC-016, with "a refused old snapshot writes nothing" |
| 031, 032 | SC-016 |
| 033, 052 | SC-022 (the two new rows of `ROWS`) |
| 040, 041, 042 | SC-017; contract cases for the five assembly sizes and three bit rates |
| 043, 044, 046, 048 | SC-020, SC-021 |
| 047 | SC-020, with "a file that cannot be replaced" |
| 049 | SC-020, with "the default export leaves `publish/` alone" |
| 045 | SC-020 (equal `audio` members, "the same refusals"), SC-023 |
| 050, 059 | SC-019 |
| 051 | SC-020, SC-023 |
| 053, 064 | SC-036, SC-020 |
| 055, 056 | SC-018, "upright places and roles"; SC-024 |
| 057, 058 | SC-018, SC-024 |
| 060 to 063 | `assembly-thumbnail.test.ts`, SC-025 |
| 070, 072 | `npm run check:plugin-names`, `npm run check:no-ai`; `package.json` unchanged |
| 071 | `format-doc.test.ts` compares the tables; the commit of step 3 holds both |
| 073 | Review: no new test pins a number of rules |

`tools/lint-demo-plugin-names.js` scans `src/`, `authoring/` without examples, `patterns/`, `host/src/`, the schemas and `package.json`, but not
`publishing/`. FR-070 names the presets too, so `publishing-presets.test.ts` checks the five files against the plugin folder names. The lint's
scan list stays (spec: no new exception, and a wider list is not asked for).

### 7.4 Existing tests that change

Their purpose stays; what they state about "one type" or "twelve kinds" changes.

| Test | Change |
|---|---|
| `authoring-doc.test.ts` :114-124, :663-695, :997-1030, :1097-1106 | Every type has a section; "Not yet templated" and its case go; the planted missing section is one of the new ones |
| `validator-rules.test.ts` | Its text stays. It needs the four new fixture folders of section 7.1, in the step that adds the rows |
| `authoring-examples-profundum.test.ts` :61, :149 | A third list, `TYPE_NAMES`, the seven `type-*.json`. The folder must hold `EXPECTED_NAMES` and `TYPE_NAMES`. The type files are validated against the snapshot with a schema only |
| `authoring-pack-profundum.test.ts` :105-117, :166-180 | The pack with a schema has seven more examples. The pack without one has those type examples that use no presentation action, which the test finds by content, because their names do not say it |
| `schema-findings.test.ts:156-160` | `allowed.values` is `DEMO_TYPES` |
| `contracts/demo-file/fixtures/invalid/demo-type-unknown.json` | A name that is still unknown |
| `rules-table.test.ts:154`, `manifest.test.ts:476`, `capture-paths.test.ts:333`, `not-recorded.test.ts` | The four kinds; no `not-recorded` line for them |
| `guide-doc.test.ts` | Request and paste sentence from `EV/trial-rules.mjs`, `seedProblem` still from Phase 16; its ten steps stay, and `catalog-diff` joins the allowed commands; `ROWS` gets the empty type field and the two new sections (SC-022) |
| `validator-registry.test.ts`, `catalog-complete.test.ts`, `authoring-catalog.test.ts` | Rows and `demoTypes`; `example-catalog.json` is written again by the builder |
| `metadata-diff.test.ts`, `metadata-cli.test.ts` | The new form of value, element, preset and pattern lines |
| `cli.test.ts`, `assembly-status.test.ts`, `assembly-cues.test.ts`, `assembly-text.test.ts`, `narration-holds.test.ts`, `narration-fit.test.ts` | New arguments; wide values unchanged |

---

## 8. Build integration

### 8.1 `package.json`, configuration

No new script and no new dependency. The globs of `test:contracts` already cover `contracts/catalog/` and `contracts/assembly/`.
`.gitattributes` gets two lines, because these texts are compared byte for byte and `core.autocrlf` is true on Windows checkouts:
`apps/krate-demo/tests/fixtures/assembly/default-export/** text eol=lf` and
`apps/krate-demo/contracts/assembly/render-configuration.schema.json text eol=lf`. The second file has no attribute today (`git check-attr`:
unspecified), so a fresh checkout, the one of CI included, would write it with CRLF and SC-036 would be red there only.

### 8.2 CMake, clang-tidy

No C++, so no CMake target, no clang-tidy target and no scan root changes.

### 8.3 CI and the commit gate

- `.github/workflows/demo-ci.yml` does not change. Job `orchestrator-windows` runs vitest (step "vitest"), the contract globs, the no-AI check and the
  name lint; `native-windows` must stay green without a change.
- Only CI can prove SC-030: `orchestrator-windows` for SC-001 to SC-022 and SC-033 to SC-036.
- The path filters cover `apps/krate-demo/**`, but not `specs/krate-demo-phase22/**` or `specs/krate-demo/trials/**`, which three tests read. A change
  only there does not start the workflow. The guide test has read a phase folder in this way since Phase 16, so this is left as it is.
- CI installs no FFmpeg, so `test:assembly` does not run there.

### 8.4 Gates per task

`npm run typecheck`, `npm run lint` (`--max-warnings 0`), `npx vitest run`, `npm run test:contracts`, `npm run check:no-ai`,
`npm run check:plugin-names`. Steps 9 to 11 also `npm run test:assembly`, alone on the machine. Steps 12 and 13 also
`node --test "specs/krate-demo-phase22/evidence/*.test.mjs"`. No plugin test executable is reached, so no `run-gate.js`, clang-tidy or CPU lane runs.

Step 3 is one commit of several tasks. Its tasks run the test files they change; the whole list runs once, when the last of them is done and before
the commit. No step ends with a red test.

### 8.5 Order of work

Every step starts with its failing test. The main loop commits.

0. The texts of section 0.1 into `spec.md`; `EV/records/start.md` with the phase base.
1. Phase-base fixtures (section 7.1), written by the unchanged code, the two lines of `.gitattributes`, and the two tests, green.
2. The helper changes: `actions[].sample`, the fake's new call kinds.
3. **One commit:** demo-file schema, `demo-types.ts`, rule rows with their four fixture folders, `tables.ts`, `catalog.ts`, `complete.ts`, `FORMAT.md`,
   catalog schema and fixture; the rules of sections 3.1 and 3.2. With it, everything of `AUTHORING.md` that `authoring-doc.test.ts` ties to the
   two schemas: the general part, the seven templates with their outlines (SC-006), the demands (section 3.10), the end of "Not yet templated", the
   `demoTypes` rows, and the changes to that test. SC-001 covers five of its six places here; `GUIDE.md` joins in step 12.
4. `holds.ts`, `fit.ts`, `narration-plan.ts`, `import-voice.ts`.
5. `diff.ts`, `changed-uses.ts`.
6. `catalog-diff`, the previous snapshot, `changes.json`.
7. `### Reading changes.json` in `AUTHORING.md`, the example name class, the seven examples with the two changed Profundum tests,
   `examples-review.md`.
8. `layout.ts` with its three users; the default-export fixture must stay green.
9. Assembly schema, `editList`, `audio.ts`, `graph.ts`, `check.ts`, `mp4-boxes.ts`.
10. `thumbnail.ts`, `work-folder.ts`.
11. Kinds, project schema, `publishing/`, `publishing.ts`, `export-preset.ts`, `status`.
12. `EV/trial-rules.mjs` with its test, then `GUIDE.md` and `guide-doc.test.ts`, which reads it; the `GUIDE.md` case of SC-001.
13. The other lane scripts, `lanes.md`, compliance.

Steps 4, 5 and 8 touch no common file and can run side by side after step 3. **Phase 25** changes the files of step 3 as well. Whichever phase is built
second takes the other's rows as they are and writes `example-catalog.json` and the documents' tables again from the code.

---

## 9. Plugin-side changes

None. No file under `plugins/` changes: no `editor.uidesc`, no state, no `process()`, no presentation schema. So the audio-thread, state-path,
editor-baseline, block-rate and presentation lints are not reached, and no default look can change. `plugins/profundum/CHANGELOG.md` is only read by one test.
If a later release removes the sentence of `feature_update`, that test fails and the example gets another one.

---

## 10. Lanes that need the user or the main loop

Scripts and `lanes.md` are in `EV/`. **No agent runs a lane, and none is in a gate.** Exit codes as in Phases 16 and 18: 0 passed; 1 a check failed or
a judgement is open; 2 usage or a missing precondition, nothing started. The last line is `<lane>: PASS <n>/<n> checks` or names the check. A script
reads no stdin.

**`lane-common.mjs`.** Phase 16's helpers bind their folders to Phase 16 (`specs/krate-demo-phase16/evidence/lane-common.mjs:18-49`), and
`F:/tmp/krate-demo-phase16/` holds the kept project that E22 needs. So:
- By name, never with `export *`, it re-exports what holds no folder of a phase: `busyMachine`, `requireTool`, `sha256File`, `writeJson`, `headCommit`,
  `listing`, `compareListings`, `checkInstallsOff`, `PHASE_TREE`, `bundleOf`, `loadApp`, `checkList`, `errText`, `abs`, `APP_DIR`, `MAIN_TS`,
  `TRIALS_DIR`, `readVersioned`, `seedProblem`, `redactor` and `hostProcesses`.
- It defines its own `RECORDS_DIR`, `SCRATCH_DIR` (`F:/tmp/krate-demo-phase22`), `laneRecords`, `laneScratch` and `phaseBase` (from
  `EV/records/start.md`).
- It wraps `runChild` and `runApp`. Theirs put `TEMP` and `TMP` into Phase 16's scratch folder unless `env` names others (`runChild`), so the wrappers
  always pass this phase's.

**The run configuration.** One function there, `laneConfiguration()`, serves B22, T22 and L22. It reads
`specs/krate-demo-phase16/evidence/projects/profundum/run-configuration.json` (960 × 600, the default process settings, the update-state seed). The script
ends with exit 2, nothing started, when the application's `readRunConfiguration` refuses the file or `seedProblem(configuration)` is not null. Each project
is made in this order: `init`, the file's bytes as `run-configuration.json`, `metadata`. So the first host start already has the seed.

**B22, build and pack.** Main loop. The user first closes every host that has Profundum loaded.
- `node EV/lane-b22.mjs`. Exit 2 with the reason, nothing built, when the machine is busy (`busyMachine`), when `build/krate-demo-probes` is not
  configured or an install switch is not OFF (`checkInstallsOff`), or when `KRATE_PRESENTATION_API` is not ON there (`cacheValue` and `readCache`, as
  `lane-b11-build.mjs:193` does). Then one capped Release build of `krate_demo_host` and `Profundum` in that tree with `cappedBuild` and
  `warningCheck` of `specs/krate-demo-phase11/evidence/lane-b11-build.mjs`.
- The tree is gone after every `node tools/clean-test-output.js --apply` (C10). `lanes.md` therefore has the command that makes it again, the one of
  `specs/krate-demo-phase10/tasks.md:700`, run once from the repository's root:

```
"C:/Program Files/CMake/bin/cmake.exe" -S . -B build/krate-demo-probes -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DSMTG_CXX_STANDARD=20 -DVSTWORK_BUILD_TESTS=ON -DVSTWORK_BUILD_KRATE_DEMO_PROBES=ON -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF -DGIT_EXECUTABLE="C:/Program Files/Git/cmd/git.exe"
```

- Then `init`, the run configuration, `metadata` twice, `export-pack` with and without `--changes-from`, `catalog-diff` with all seven examples. The
  second old snapshot is made by `changedCopy` of `EV/trial-rules.mjs`, the function T22 uses.
- Record: `EV/records/lane-b22/result.json` and logs.

**T22, seven trials.** The user. A new chat of an LLM of their choice for each type; it gets only the pack, `manual.html` and the request with its
fields filled in. The user saves each whole reply to a file.
- `node EV/trial.mjs start <type> [--old-snapshot <file>]` writes the record folder, the pack and the request; `round <record> <reply file>` validates
  and prints the next message; `--check <record>` judges a closed trial.
- **The old snapshot of `feature_update`.** `start feature_update` always makes the pack with `export-pack --changes-from`; `--old-snapshot` with another
  type is a usage error.
  - With `--old-snapshot <file>`, a real snapshot: exit 2 when `readOldSnapshot` refuses it, when it is of another plugin or when its version is not
    lower than the current one.
  - Without it, `changedCopy(snapshot)` of `trial-rules.mjs` takes one parameter and one plugin preset out of the current snapshot, lowers the plugin
    version and changes the bundle hash. The plugin preset goes from `authoring.presets` and `adapter.presets`. References to the two entries stay as
    they are (the snapshot's schema does not check them), so the change list has exactly four lines: version, bundle and two `added`.
  - The record gets the file as `old-snapshot.json`, and `trial.json` gets `oldSnapshot` with `origin`, `real` or `changed copy`, and its SHA-256.
  - `--check` reads the pack's `changes.json` with `readVersioned(file, { version: 1, what: 'change report' })`. It fails without an `oldSnapshot.origin`
    of these two, when `from.snapshotSha256` is not the recorded SHA-256, or when both plugin versions are equal.
- It imports `countTrial`, `extractJsonBlock` (`specs/krate-demo-phase8/evidence/lane-common.mjs`) and `runRound` (`lane-t8-trial.mjs:205`) unchanged.
- `EV/trial-rules.mjs` is pure, as Phase 16's is: the request, the type check, the fixed sentences and `changedCopy`. `trial.mjs` loads the
  application's functions with `loadApp` and hands them in. The used waits are counted per segment with `hasUsedNarrationWait`, so script and
  validator count the same. The guide's test can import the file without starting anything.
- Record: `specs/krate-demo/trials/<date>-profundum-phase22-<type>-<n>/`. Seven passing records are needed.

**E22, three presets.** Main loop, then the user.
- `node EV/lane-e22.mjs run <kept project>`: `status` and the length of the finished video first. Exit 2 when a recording is not current, or
  when the video is longer than the shortest `maxDurationMs` of the three presets (10 min, `web`). The script reads the presets with the application's
  `readPreset` through `loadApp`, so version and schema are checked; a refused one is exit 2. Then a copy in the scratch folder, three exports, and
  the measures of SC-028.
- The user looks at the upright video and the thumbnails of `youtube` and `instagram-reels` and answers. `node EV/lane-e22.mjs judge` reads
  `EV/records/lane-e22/answers.json`, which the main loop writes from the user's words.
- Record: measures and hashes, no video.

**L22, talk, then listen.** Main loop on the user's desktop, then the user.
- The user first puts one voice file for each narration entry into a folder outside the repository, unlocks the desktop, turns notifications off and
  leaves mouse and keyboard alone. The voice files are AI-generated, and no text of the lane says anything else.
- `node EV/lane-l22.mjs prepare` makes the project with the run configuration above, puts `type-feature_deep_dive.json` into it as `demo.json` and
  writes the narration script. `run --voices <folder>` first checks the project's own `run-configuration.json` again in the same way (exit 2), because
  it opens the real editor. Then it imports, runs, exports and measures the first note after each narration wait. `judge` reads the user's answer
  about the pace.
- Record: `EV/records/lane-l22/`.

**CI.** The user opens the roadmap's one pull request. A line with the run's address goes into `EV/records/ci.md`. PENDING-CI until then.

**Order:** code and gate, B22, T22, E22, L22, CI. **Restarts:** as in the spec. **Stays on disk:** while E22 is open, `F:/tmp/krate-demo-phase16/` is
needed, and Phase 18's open lanes need it too. So `node tools/clean-test-output.js --apply` must not run, and no Krate Demo phase is closed through the
workflow, before E22 has passed. If the folder is gone, L22 runs first and E22 takes its project.

**Not needed:** pluginval, `tools/gen-screenshots.js`, clang-tidy, the CPU lane.

---

## 11. Risks and mitigations

| Risk | Mitigation |
|---|---|
| Another FFmpeg version handles `setts` or `negative_cts_offsets` differently | The export checks boxes and lengths of every file it makes. `npm run test:assembly` measures click against flash at both rates |
| A stand-in accepts arguments that the real FFmpeg refuses | The fake refuses a render without the three arguments. Steps 9 to 11 end only with a green `test:assembly` |
| The wide layout changes by accident | The fixture of SC-019 is written before the first change and never again, with two planted faults |
| The new hold rule changes a segment without a narration wait | Every new branch needs `narrationWait`; SC-008 compares 1000 plans with the old arithmetic |
| A log recorded before this phase meets a file with the flag | The flag is part of the `segment-replay` part, so that recording is stale and is refused as today |
| Preset, project setting and assembly disagree about what is current | One function, `publishedSettings`, serves `export` and `status`, and `export` compares the whole assembly text |
| The last video is open in a player while the preset is exported again | `video.mp4` is moved aside first; any failed move puts all four back (section 3.9), and a test fails each of the eight renames |
| The process ends between the moves | The hashes differ or a file is missing; `status` shows it, and the next export makes all four |
| A lane's editor looks for an update on the network and shows a notice in the video | One checked run configuration with the seed for B22, T22 and L22; exit 2 without it |
| A rename in the change list is wrong (two values exchanged) | Matching by a unique name comes first. Exchanged numbers are two `changed` lines, and both make a file fail |
| An example claims something the plugin does not do | `examples-review.md` gives a source for each sentence of `feature_update`; the other examples carry `references` like today's |
| Phase 25 and this phase edit the same tables | Tests compare documents with the code and pin no total; section 8.5 says how the second one merges |
| Seven trials cost the user time | They are independent and may be done on different days. A failed one restarts only its type |
| The upright picture is small (960 px on 1080 × 1920) | Stated in the spec (DS13); the user judges it in E22. Zoom is Phase 23 |
| A destination changes its limits | A preset is data with the source and the date it was read |

---

## 12. Plan decisions

- **PD1.** `demo_type_duration` is judged in `segmentFindings`, where the run is computed, and only when every segment resolved in order.
- **PD2.** `demoTypes` is optional in the catalog's schema and always written, like `pronunciation` and `elements`, so an older catalog stays valid.
- **PD3.** One function finds what still runs at a moment. The hold points and `narration_wait_not_quiet` both use it.
- **PD4.** `narration_wait_not_quiet` judges every narration wait, `narration_wait_too_short` only the first, which decides.
- **PD5.** The first narration wait keeps its own hold point against a marker and, when actions follow, beside the segment's end. The log's list of hold
  points stays complete.
- **PD6.** A freeze at a narration wait has `marker: null` and `place: 'narration_wait'`. No stored contract holds either.
- **PD7.** The recorded end of a wait is read from the log by the action's index. The log's version stays 1, because the member exists.
- **PD8.** The relation of covered elements counts as prose: it says which elements a panel hides, and `validate` already judges its effect.
- **PD9.** A renamed parameter or plugin preset is matched by its old **and** its new ID. `ChangeLine.id` stays the new one, as in the list today.
- **PD10.** The verdict follows FR-024 exactly: `invalid` before `uses changes`. For an `invalid` file the uses are listed too.
- **PD11.** `contextOf` and `runConfigurationOf` in `src/cli/validation-inputs.ts` serve `validate` and `catalog-diff`, so both judge a file alike.
- **PD12.** `changes.json` is `ChangeLine`s as they are. One implementation makes the printed and the written list.
- **PD13.** No edit list needs three things together: 1024 samples cut before the encoder, `-use_editlist 0` with `negative_cts_offsets`, and `setts` for
  the last packet. All three hang on `format.editList === false`. The renderer learns nothing about presets.
- **PD14.** The two MP4 facts are read by an own box reader. ffprobe reports neither.
- **PD15.** The preset export stages its files in `publish/.work`, not in `render/.work`, because a render empties that folder first
  (`render.ts:103`). No ID can be `.work`.
- **PD16.** The thumbnail's title is broken at words. The smaller size is used when the larger one would need more lines than the quarter holds.
- **PD17.** The thumbnail is rendered before the video: it takes a moment, and a fault shows early.
- **PD18.** The thumbnail's plan is not stored in the assembly. It follows from the same inputs, which are recorded.
- **PD19.** The four published kinds have equal inputs and none of them is an input of another, so they are stale together (DS10).
- **PD20.** For published files `modified` and `missing` win over a changed setting (FR-048). The default export's three kinds keep P15's rule.
- **PD21.** Replaced members are printed also when both values are equal, because FR-044 asks for a line for each member that both set.
- **PD22.** `withAssemblyProject` reads the preset before the lock, so a wrong ID or a broken preset leaves no trace in the project.
- **PD23.** `work-folder.ts` holds what `render.ts` and `thumbnail.ts` share. No second copy of the hash check or the error texts.
- **PD24.** The pack's example check asks for no type example. A plugin without them gets one printed line (FR-008).
- **PD25.** The four published files are replaced all or none: the earlier ones are moved aside first and moved back when a rename fails. Moving
  only the video first would still leave a mixed set when a later rename fails, which FR-047 forbids. The whole folder is not swapped,
  because it may hold a file of the user.
- **PD26.** The findings of SC-003 are a closed list of the phase base's files. New files are judged by the tests that bring them.
- **PD27.** `AUTHORING.md`'s templates change in the same commit as the schemas, because `authoring-doc.test.ts` compares them. The guide's request
  comes later, with the file it is compared with.

No new decision is left to the user. The spec's own proposals stay open for the user's review: the ranges of FR-001, the lengths, audio bit rates and
loudness values that FR-041 marks as choices of the spec, and the bar of five paste-back rounds. All but the last are data.

---

## Review notes

Revision of 2026-12-27. All review issues were applied; none was rejected and no threshold changed. Solved differently from the suggestion, or
going further:

- **Failed moves (FR-047).** The earlier files are moved aside and restored, not only the video moved first (PD25).
- **`lane-common.mjs`.** `runApp` was named as independent of a phase. Its `runChild` puts `TEMP` into Phase 16's scratch folder, so both are wrapped.
- **Rule fixtures.** None of the four new rules needs a `context.json`.
- **A third Profundum test** counts the examples too (`authoring-pack-profundum.test.ts`: 10 and 21). It was in no issue and is now in section 7.4.
