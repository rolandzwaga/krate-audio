# Krate Demo Phase 16: End-to-End Workflow and First-Prototype Acceptance. Technical plan

**Status:** DRAFT plan for the reviewed spec. No implementation yet. Windows only (user ruling 2026-12-15).
**Date:** 2026-12-25. **Base:** `feat/krate-demo` at `17e9a0e72`.
**Spec:** `specs/krate-demo-phase16/spec.md` (DS1-DS9, FR-001 to FR-034, SC-001 to SC-023). A plan decision (PD) that refines
the spec says so. All PDs are listed in section 12. Section 12.1 holds the new text of the spec rows that change, and the first
step of section 8.5 writes it into the spec.

**THE APPLICATION CONTAINS NO AI.** Nothing here adds a model call, a speech service, an MCP server or a network call. The
LLM of the trial runs in the user's own tool, and the user carries every file to it and back.

---

## 0. Reading guide and corrections to the spec

Paths are relative to `apps/krate-demo/` unless they start with `specs/`, `tools/`, `plugins/`, `extern/` or `.github/`.
`evidence/` is `specs/krate-demo-phase16/evidence/`. Every `file:line` was read for this plan at `17e9a0e72`.

| Spec text | What the code says | Consequence |
|---|---|---|
| FR-018: the demo file and the trial record are filled in after T16 | The one-segment edit and the new narration text name a segment, an action and a narration ID of the LLM's file, so they can't exist before T16 either | All four members may be `null` until T16 is finished. `acceptance.mjs` refuses a null, `trial.mjs` does not read them (R4) |
| FR-018, FR-033: the data file names the manual file | The manual is a generated page. `tools/gen-site.js` writes it to `--out` (:32-34) and needs pandoc. The only copy in the repository belongs to the Phase 8 trial | The page is generated once and committed beside the run configuration (PD6) |
| FR-014 point 3: the control is visible at the change | A change at content time 0 has no content frame before it, so A16 could not make the pair of SC-015 | The change starts at least 100 ms after the segment's start (R1) |
| FR-014 point 3: visible is what `followView` says | "A popup is not followed" (`src/validator/presentation-walk.ts:78`). A popup the file left open can cover the control, and the second question of SC-015 would be "no" | A change while a popup is open does not count (R2), and the request says so (R7) |
| SC-015: the last frame before the change, the first at least 500 ms after its end | Video time is a frame's timestamp, never index / rate (`src/capture/verify.ts:11`), and the pre-roll offset aligns only to one frame either way (`:338-343`) | The frame before is the last one before the change minus one frame period; the control stays visible 100 ms longer than the 500 ms (R1, R9) |
| FR-018, FR-019, SC-014, SC-016: one record folder per lane | V16 or A16 with a second data file would replace the first plugin's record, which FR-019 names as an input | The plugin's name is part of each folder's name (R8) |
| FR-018: the data file names the run configuration | The application reads it only from the project folder (`src/engine/run-configuration.ts:63-64`). `validate` uses its defaults when it is missing (`src/cli/validate.ts:27-29`), `run` exits 2. Without its update-state seed the opened editor looks for updates on the network (`plugins/profundum/src/controller/controller.cpp:965-968`) | Both scripts copy it into the project after `init`; both refuse one without a usable seed (R10) |
| DS6: `runRound` is imported | It refuses a round when the previous one has no `message.txt` (`specs/krate-demo-phase8/evidence/lane-t8-trial.mjs:211-216`) | `trial.mjs` writes the message of an incomplete round before the user sends it, which FR-013 asks for anyway |
| SC-001: reuse of `scripted-capture` | It writes text stubs as video and WAV (`fileFacts(file, bytes: string)` in `tests/helpers/scripted-capture.ts`). The chain goes on to `preview` and `export` | One additive option writes a real float WAV (section 3.4) |

`plugin-build` is not in the list of required inputs (`src/cli/narration-inputs.ts:32-36`). A replaced or changed build shows as
`plugin-metadata is stale (plugin-build ...)`, because the snapshot has the build as its input (`src/project/kinds.ts:55`). The
message names `krate-demo metadata, then krate-demo validate`, which repairs it. So FR-007 point 2 needs no code change.

---

## 1. Summary

Most of this phase is proof. The application changes in four small places:

1. `src/cli/help.ts` names the step of each subcommand, and `GUIDE.md`.
2. `src/narration/readiness.ts`, `src/cli/assembly-inputs.ts` and `src/cli/preview.ts` end their refusal lines with the command that
   repairs them.
3. `krate-demo.cmd` starts `src/cli/main.ts`.
4. `GUIDE.md` is new.

Around them: four new Vitest files, one additive option in each of two test helpers, and the scripts of the lanes. The scripts share one pure
module for the trial's rules, `evidence/trial-rules.mjs`, so that the trial, the acceptance script and the guide's test cannot
disagree on the request, the fixed sentence or what "a change that can be seen" means.

No C++, no CMake, no host method, no plugin source, no schema, no `FORMAT.md` text, no npm package and no workflow changes.

### 1.1 What was checked for this plan

- Read: the files cited below. Read in part or by search only: `specs/krate-demo/probes/results.md`. Nothing here rests on it beyond
  what earlier phases already took from it.
- Run: `node --version` (v24.23.0), `ffmpeg -version` and `ffprobe -version` (9.1-full_build, gyan.dev), `ffmpeg -h filter=apad`.
- Tried in a scratch folder: `buildAssemblyProject` and `buildNarrationProject` in a plain Node process, although they import `vitest`
  through `engine-run-context.ts:13`. The second one with the fixture plugin's snapshot, two waits, a parameter change and an added
  `provenance`: `validate` passed and every recorded artifact was `current`.
- Tried on a generated file with a gap and a start time of 0.5 s: `select=eq(n\,<index>)` gives the frame that ffprobe lists at that index.
  Plain `-ss` with the listed timestamp gave another one.
- Not run: any test, build, lint, recording or export. `krate-demo.cmd` was not tried out.

---

## 2. Architecture

```
  outside the application                      the application (unchanged commands)
  -----------------------                      --------------------------------------------------------
  user + LLM tool                              init > metadata > export-pack
      |  pack, manual, request.md                      |
      v                                                v
  reply.txt --- trial.mjs round ---> validate (runRound, Phase 8) ---> round.json, message.txt
      ^                 |
      |                 +-- trial-rules.mjs: missingItems(), visibleChanges(), countRounds()
      +--- message.txt -+
                        confirm (SHA-256 of the last demo.json)
                                |
  user's voice files --- v16-voice.mjs ---> record.json (names, hashes)
                                |
  acceptance-<plugin>.json --- acceptance.mjs --voices <folder> --- child processes: node src/cli/main.ts ...
                                |            finished project in F:/tmp, copy for the regeneration checks
                                +--> frames/, judgement.md --> main loop --> acceptance.mjs <data file> --judge
                                |
  user watches --- lane-u16.mjs ---> record.json, --keep <folder>
                                |
  acceptance.md --- check-acceptance.mjs
```

### 2.1 Order inside `acceptance.mjs`

1. Arguments, data file, preconditions (exit 2 with nothing written).
2. The "no AI inside" check with its self-test (FR-024).
3. Listing of the system folders, version 1.
4. `init`; the data file's `runConfiguration` copied byte for byte to `<project>/run-configuration.json`; `metadata`, which gives its seeds to
   its own host sessions too (`src/cli/metadata.ts:148-154`). The file is in place before the first `validate`, so `validate` and `run` judge
   under the same configuration. Then the rule of FR-014 point 3 against the current snapshot; fewer than two parameters left stops the run.
5. The planted error: the file with one unknown parameter ID, then `validate`, `run`, `export`. Each must exit 1.
6. The original bytes: `validate`, `export-pack`, `narration-script`.
7. `import-voice` and `run`, in the order `VOICE_FIRST` gives (`src/narration/constants.ts:11`). With `VOICE_FIRST` false:
   `run`, `import-voice`.
8. `status`; one `run --segment <id>` for each segment with `needs_rerecording`, once.
9. `preview`, `export`, `status`. The checks on the finished project: §19.5 steps 1 to 9, twelve kinds, trace, video check.
10. The frame pairs and the empty `judgement.md`.
11. In a copy: the replaced voice, the changed text, the changed segment, the planted error before `export`.
12. Listing version 2, the check for a host that is still running, the verdict.

The final video is finished before step 11, and step 11 never writes in the finished project (DS9).

---

## 3. Module design

### 3.1 `src/cli/help.ts` (change, FR-006)

`HELP_TEXT` only. The usage part of each line stays. The step goes to the end of the description:

```
  init <projectDir> --module <bundle.vst3>   create a demo project for one plugin bundle (step 1)
  metadata <projectDir> --host <exe> --sidecar <file>   generate or regenerate the plugin metadata snapshot (step 1)
  export-pack <projectDir> --out <parentDir>   write the authoring pack an LLM writes demo.json from (step 1)
  validate <projectDir>  print the outline, validate demo.json and write validation/validation-report.json (steps 5 and 6)
  run <projectDir> --host <exe> [--dry-run] [--segment <id>]... [--resume]   validate demo.json, then replay it (step 7;
      with --segment also step 10)
  presentation <operation> ...            (unchanged: belongs to no step)
  narration-script ...                    (step 8)
  import-voice ...                        (step 8; also step 10)
  preview <projectDir>  render a small preview, also while voice files are missing (step 9)
  export <projectDir>  render the final video with subtitles and chapters (step 10)
  status ...                              (unchanged: belongs to no step)

The ten steps, from the plugin to the video: GUIDE.md, beside krate-demo.cmd.
```

Every entry stays on one line in the code; it is wrapped here for reading. The paragraph "Outside the application (plan section 15,
steps 2 to 5)" (:22-24) stays word for word. Runs on the CLI's main thread; no error path.

### 3.2 `src/narration/readiness.ts` (change, FR-007 point 5)

```ts
/** The command that records one segment again (specs/krate-demo-phase16/spec.md FR-007). */
export function runSegmentCommand(projectDir: string, segmentId: string): string;
// krate-demo run "<projectDir>" --host <exe> --segment <segmentId>

/** The whole `not_recorded` line of the table below, for `readiness` and for `preview`. */
export function notRecordedLine(projectDir: string, segmentId: string): string;

function refusalsOf(judged: JudgedSegment, projectDir: string): readonly string[];   // was: (judged)
```

`readiness(project, voiceFirst)` passes `project.pm.projectDir`. The lines, each still one segment and one reason:

| Reason | Line after `segment <id>: ` |
|---|---|
| `not_recorded` | `it has no current recording; run krate-demo run "<dir>" --host <exe> --segment <id>` |
| voice `missing` | `voice file <nid> is missing; run krate-demo import-voice "<dir>" --from <dir>` |
| voice `stale` | `voice file <nid> is stale: the text changed since the import; run krate-demo import-voice "<dir>" --from <dir>, with --confirm-text <nid> if the old recording still fits the new text` |
| voice `unusable` | `voice file <nid> is unusable: <reason>; run krate-demo import-voice "<dir>" --from <dir>` |
| `needs_rerecording` | `it has to be recorded again, its narration needs <n> ms more; run krate-demo run "<dir>" --host <exe> --segment <id>` |
| `does_not_fit` | unchanged |

The type `Readiness` (`src/narration/index.ts:61-67`) does not change. `export` prints these lines already (`src/cli/export.ts:35`), and
so does `preview` after a successful render (`src/cli/preview.ts:41`). **`src/cli/preview.ts` (change):** its refusal for a segment without a
recording is a text of its own without a command (`:28`). It becomes `missingRecordings.map((id) => notRecordedLine(projectDir, id))`, so both
commands print the same line for the same state. `recordingProblems` normally finds this state first; the line is the guard behind it.

Phase 14's and 15's lane scripts read none of these lines (searched in `specs/krate-demo-phase12` to `phase15`, `evidence/*.mjs`).

### 3.3 `src/cli/assembly-inputs.ts` (change, FR-007 point 4)

- `recordingProblems` (:265-289): the line becomes
  `` `segment ${id}: ${problems.join('; ')}; run ${runSegmentCommand(projectDir, id)}` ``. The function has `projectDir` already.
- `removedSegmentLines` (:292-298) uses `runSegmentCommand` for its command. Its output does not change.

Several problems of one segment stay on one line, because one command repairs all of them. Exit codes and the point at which nothing has
been written yet do not change (`underLock`, :130-140).

### 3.4 `tests/helpers/scripted-capture.ts`, `assembly-project.ts` (changes, test code only)

```ts
export interface AttemptScript {
  // ... as before
  /** Writes the take's WAV instead of the stub text; the file facts are taken from what it wrote. */
  readonly writeWav?: (file: string, take: { readonly sampleRate: number; readonly contentStartSample: number;
    readonly contentEndSample: number }) => void;
}
```

The chain's tests pass a function that calls `writeFloatWav` with `sine` (`tests/helpers/capture-wav.ts:13`, `:82`), as
`assembly-project.ts:184-197` does. Without the option every existing test behaves as before.

`AssemblyProjectOptions` gets `snapshot?: Snapshot`, which `buildAssemblyProject` hands to `buildNarrationProject`; that function has the option
already (`narration-project.ts:162-163`). The planted projects of SC-011 need it: the default snapshot,
`tests/fixtures/demo-files/profundum/plugin-metadata.json`, has no presentation elements.

### 3.5 `tests/helpers/workflow-chain.ts` (new)

One helper drives the real command functions, so each test reads as the ten steps.

```ts
export interface ChainOptions {
  readonly demo: (snapshot: Snapshot) => unknown;             // written as demo.json after `metadata`
  readonly voices: Readonly<Record<string, FakeVoice>>;       // by file name, tests/helpers/fake-audio-tool.ts
}
export interface CommandEnd { readonly exitCode: number; readonly stdout: string; readonly stderr: string }
export interface Chain {
  readonly dir: string;                                       // the demo project
  readonly env: NodeJS.ProcessEnv;                            // TEMP, TMP, APPDATA, LOCALAPPDATA, ProgramData redirected
  readonly starts: { host: number; recorder: number; ffmpeg: number };
  command(name: CommandName, ...args: readonly string[]): Promise<CommandEnd>;
  replayHashes(): Promise<ReadonlyMap<string, string>>;       // '<kind>/<key>' to SHA-256, from the manifest and the disk
  copyTo(root: string): Chain;
}
export function openChain(root: string, options: ChainOptions): Promise<Chain>;
```

- **Seams.** `metadata`: `MetadataDeps.launcher` (`src/cli/metadata.ts:32-35`) with the fake host core that
  `metadata-presentation.test.ts` uses. `run`: `RunCommandDeps.engine` (`src/cli/run-command.ts:103`) with `fakeEngineHost` over the
  snapshot that `metadata` wrote, and `scriptedCapture`. `import-voice`: `fakeAudioTool`. `preview` and `export`: `fakeFfmpeg` through
  `AssemblyCommandDeps`.
- **Clock.** Only `run` needs the fake clock, so only it goes through `driveEngine` (`tests/helpers/engine-run-context.ts:274`).
- **Environment.** `metadata` takes its work folder from `os.tmpdir()`. The five variables are therefore set in `process.env` too, and
  put back after each test. No other test shares the process's variables, because Vitest runs test files in separate workers.
- **The demo.** The fixture plugin of `metadata-fixtures.ts` (two parameters, two pages). Two segments: `select_page`, a
  `presentation` action, `set_parameter`, `play_note`, waits, one `needsReview` narration.
- **Cost.** The finished project is built once per file in `beforeAll` and copied per test. The tests of one file run in sequence.

### 3.6 `GUIDE.md` (new, FR-009 to FR-011, FR-031)

Order of the document:

1. What the application does and never does. 2. What you need. 3. Build once. 4. Start the application. 5. Configuration files.
6. Which plugin is loaded. 7. Prepare the desktop. 8. **The ten steps.** 9. The sections about working with the LLM. 10. Record the
voice files. 11. Stop a run. 12. Change only the narration. 13. Change one segment.

The headings are those of SC-009's table. Each step is a heading `### Step <n>: <plan's words>`, followed by four paragraphs that start
with `**Who:**`, `**Command:**`, `**What you see:**`, `**If it is refused:**`. `none` is allowed after `**Command:**` only.

- Placeholders: `<plugin>`, `<bundle.vst3>`, `<build tree>`, `<projectDir>`. The sidecar is `plugins/<plugin>/demo/metadata.json`.
- `krate-demo` commands in code blocks are complete, one per line, so that the test can give each to `parseCommand`.
- The request text and the fixed sentences stand in fenced blocks of their own and equal the constants of `trial-rules.mjs`.
- "Record the voice files" says that step 8 may come before step 7, and why (DS4).
- "Change only the narration" explains `needs_rerecording` and `does_not_fit` with the repair of each (FR-003).
- "Configuration files": the example `run-configuration.json` holds a `seeds` entry in placeholder form: `relativePath`
  `<vendor>/<plugin>/update_state.json`, `content` `{"last_check_epoch": 0}`, `sessionStartKeys` `["last_check_epoch"]`. The section says
  why: without it the plugin's editor looks for updates on the network during the recording, and an update notice can get into the video.
  It says that a plugin of another maker keeps such a file elsewhere or has none, and that the file goes into the project folder after `init`
  and before `metadata` and `validate`. Step 1 says the same at its place.
- "What to ask for" repeats in plain words what makes a change visible (section 3.9.1), so that the user can check the file by eye.
- "Stop a run": type `abort` and Enter (`src/cli/run-command.ts:88-97`). This is the proven way: lane C10 did it with a real run
  (`specs/krate-demo-phase10/evidence/lanes.md`, SC-020). `Ctrl+C` stops a run too when the application is started with
  `node src/cli/main.ts` (`src/cli/run-command.ts:184-189`). With `krate-demo.cmd` it goes through a batch file as well and has not been tried;
  the guide says exactly that and recommends `abort`.
- "Prepare the desktop": unlock it, turn notifications off, leave mouse and keyboard alone during `run`.
- The word `mcp` and the two method names that `tools/lint-demo-no-ai.js` looks for in every file of the application do not occur.

### 3.7 `krate-demo.cmd` (new, FR-032)

```bat
@echo off
node "%~dp0src\cli\main.ts" %*
exit /b %ERRORLEVEL%
```

- `%~dp0` is the drive and path of the script, `%*` all arguments
  (https://learn.microsoft.com/en-us/windows-server/administration/windows-commands/call, "Batch parameters"). There is no `cd`, so
  the caller's folder stays the working folder and a relative project path means what the user typed.
- The file has CRLF line ends, fixed by a `.gitattributes` line (section 8.1).
- `node` comes from PATH. Without it `cmd.exe` prints its own message and the exit code is not 0.
- Known limit of batch files: an argument with a percent sign may be expanded by the shell that calls it. The guide says to avoid `%` in
  folder names.

### 3.8 `evidence/lane-common.mjs` (new)

Re-exports from Phase 14 and 15 what fits, and adds this phase's own paths. Nothing in it names a plugin.

```js
export { busyMachine, requireTool, sha256File, writeJson, headCommit, listing, compareListings, checkInstallsOff,
  PHASE_TREE, bundleOf } from '../../krate-demo-phase14/evidence/lane-common.mjs';
export { loadApp, checkList, errText, abs, APP_DIR, MAIN_TS } from '../../krate-demo-phase15/evidence/lane-common.mjs';

export const RECORDS_DIR = 'specs/krate-demo-phase16/evidence/records';
export const SCRATCH_DIR = 'F:/tmp/krate-demo-phase16';
export const TRIALS_DIR = 'specs/krate-demo/trials';
export function laneRecords(plugin, lane, root = RECORDS_DIR);   // '<root>/lane-<lane>-<plugin>', e.g. records/lane-v16-profundum
export function laneScratch(plugin, lane);                       // '<SCRATCH_DIR>/<plugin>/lane-<lane>'
export function phaseBase();                                  // records/start.md, "Phase base:" line
export function readVersioned(file, { version = 1, what });   // throws "<what> <file>: schemaVersion <x>, this script reads 1"
export function readAcceptanceData(file, { needsTrial });     // section 4.1
export function seedProblem(configuration);                   // null, or why it does not keep the editor from a live update check
export function buildProblems(record, { gitDiffQuiet, sha256 = sha256File });  // B16's record: why it is not usable; [] if it is
export function redactor(folder, word);                       // (value) => value with every spelling of folder replaced
export function runChild(label, exe, args, { cwd, env, log, guardMs, clean });
export function runApp(label, args, options);                 // runChild with node, src/cli/main.ts and apps/krate-demo
export function hostProcesses(name = 'krate_demo_host.exe', shell = 'pwsh');   // the running ones, as pid@created
```

- **`laneRecords`**: `plugin` is the data file's member, so a lane for one plugin never touches another plugin's record or scratch folder.
  The name still starts with `lane-`, so `.gitignore`'s pattern for the listings (`records/lane-*/listing-*.json`) holds.
- **`seedProblem`** asks for a non-empty `seeds` with at least one entry whose `sessionStartKeys` is not empty. That is the rule of Phase 10
  (`specs/krate-demo-phase10/spec.md:936-941`) without a plugin's name in it.
- **`runChild`** starts the program with stdin closed and TEMP and TMP in the scratch folder, and resolves
  `{ label, exitCode, timedOut, wallMs, stdout, stderr }`. The log is written after `clean`, so no path is ever on disk in clear text. A
  command that exceeds `guardMs` is ended with its process tree, as in `specs/krate-demo-phase12/evidence/lane-c12.mjs:454-455`. The
  limits are hang guards and no timing bars: `run` 60 min, `export` and `preview` 30 min, all others 5 min.
- **`hostProcesses`** is the query of `lane-c12.mjs:502-509` with the process name as a parameter. A query that fails throws. It never gives an
  empty list, because `gate.planted` and `cleanup` would pass on one without having looked.
- **`redactor`** replaces the folder with back slashes, with forward slashes and as JSON escapes it, in any letter case, as
  `lane-c14.mjs` does for two spellings with `RegExp.escape`.
- **`buildProblems`** implements the rule of the spec's section "Order": the recorded commit is reachable, `git diff --quiet <commit>
  -- plugins dsp cmake extern apps/krate-demo/host CMakeLists.txt` is clean, the working tree is clean for those paths, and each
  binary has its recorded SHA-256. Equality of HEAD is not asked for (PD8).
- Reused scripts guard their command line (`import.meta.main` or the like), so importing one runs nothing.

### 3.9 `evidence/trial-rules.mjs` (new, pure)

No file access and no process. The caller hands in application modules, so that this file loads fast in Vitest.

```js
export const REQUEST_LINES;                 // Phase 8's REQUEST_TEMPLATE lines, then the fixed lines below
export const MANUAL_URL = '<manual URL>', MANUAL_SHA256 = '<manual SHA-256>';      // the two placeholders
export function requestText({ manualUrl, manualSha256 });                          // both filled in
export function requestProblems16(text, catalog, { manualUrl, manualSha256 });     // [] when it keeps to the template
export const PASTE_SENTENCE = 'Fix the findings in this report and return the whole corrected file.';
export const ITEMS;                         // { 1: text, ..., 6: text }, frozen
export function incompleteSentence(points); // 'The file is valid, but the request asks for more. Missing: a; b. Return ...'
export const MIN_CHANGE = 0.10, LEAD_MS = 100, AFTER_MS = 500, TAIL_MS = 100;
export function visibleChanges(demo, snapshot, app);      // section 3.9.2
export function missingItems(demo, snapshot, { manualSha256 }, app);   // the points of FR-014 that are missing, ascending
export function countRounds(rounds);        // section 3.9.3
```

`app` holds `indexCatalog` (`src/validator/catalog.ts:15`), `resolveSegment` and `releaseModel` (`src/validator/timeline.ts`),
`indexSchema`, `visibleIn` (`src/validator/presentation-state.ts:45`, `:104`) and `followView` (`presentation-walk.ts:50`).

#### 3.9.1 The request and the fixed texts

After Phase 8's eleven lines (`specs/krate-demo-phase8/evidence/lane-common.mjs:191-203`):

```
The file must also have all of this:

- At least one page or control shown with a presentation or select_page action.
- At least two different parameters changed with set_parameter or sweep_parameter.
- For at least two of the parameters that change, one change that a viewer can see: the page with the parameter's control is
  on screen from at least 0.1 seconds before the change starts until at least 0.6 seconds after it has ended, in the same
  segment, with no popup open, no other change of the same parameter, no preset load and no set of a parameter that is not
  automatable in that time.
- That change leaves the parameter with a clearly visible change from the value it had. After a preset load, a preset in the
  segment's entry included, or after a set of a parameter that is not automatable, the value of every other parameter is
  unknown: set the parameter once before you show its change.
- A MIDI phrase.
- demoType, with the video type given above.
- provenance, with manualUrl <manual URL>, manualSha256 <manual SHA-256> and your own model name as model.
```

The two entries about the visible change hold every condition of section 3.9.2, because the LLM gets no other help before the bar round
(FR-013): a condition that only the script knows would cost paste-backs that tell the LLM what it already did.

Each list entry is one line in the file. `requestProblems16` gives the first eleven lines to Phase 8's `requestProblems`, which also
refuses a field that names a catalog entry, and compares the rest line by line with `requestText`. It accepts CRLF.

`ITEMS`, joined with `; ` in the sentence:

1. `a page or a control shown with a presentation or select_page action`
2. `a change of at least two different parameters`
3. `for at least two of the changed parameters, one change that a viewer can see (the control on screen from 0.1 seconds before the change until 0.6 seconds after it, in the same segment, with no popup open, no other change of the same parameter, no preset load and no set of a parameter that is not automatable in that time, and a clearly visible change from the value it had, which is unknown after a preset load or such a set until the file sets the parameter again)`
4. `a MIDI phrase`
5. `demoType`
6. `provenance with the manual's SHA-256 from the request and the name of the model`

#### 3.9.2 A change that can be seen (FR-014 point 3)

`visibleChanges` returns `[{ segmentId, parameterId, actionPath, elementId, before, after, startMs, endMs }]`. Per segment:

1. `resolveSegment` gives the transitions with `startMs`, `endMs` and `restsAt`, and the clears.
2. The value before comes from an own walk, because an immediate transition carries no `from` (`src/validator/timeline.ts`,
   `case 'set_parameter'`). Start: the catalog's defaults, then the entry preset (all unknown) and the entry parameters. In action order:
   a `load_preset` makes all values unknown; an instant set of a parameter that is not automatable makes all others unknown; every
   transition leaves `restsAt`. This is the rule `resolveSegment` itself uses for `known`.
3. The **window** of a transition goes from `startMs - LEAD_MS` to `endMs + AFTER_MS + TAIL_MS`. `TAIL_MS` is there because the frame after
   the change is up to one frame period later than 500 ms, and the alignment of picture and sound is off by up to one more
   (`src/capture/verify.ts:338-343`). A file that leaves the page exactly 500 ms after the change could show the next page in that frame.
   A transition counts when all of these hold:
   - the value before is known;
   - the difference is large enough. Continuous (`stepCount` absent, `src/metadata/join.ts:107`): `Math.round(|a - b| * 1e6) >=
     100000`, because 0.6 - 0.5 is less than 0.1 in binary. Stepped: another step by the SDK's rule `min(n, floor(v * (n + 1)))`
     (`extern/vst3sdk/pluginterfaces/base/futils.h:92-97`);
   - the window lies inside the segment, from 0 to `durationMs` (R1);
   - no other transition of the same parameter and no clear by another action lies in the window (R3). A set of a parameter that is not
     automatable is a clear itself (`src/validator/timeline.ts`, `case 'set_parameter'`); its own does not count against it;
   - an element with this parameter in `relatedParameters` is visible in every view of the window;
   - no popup is open in the window (R2). A popup is open from an `open` action on an element of type `popup` until its `close`, a
     `reset_presentation_state` or the segment's end.
4. **Views.** `followView` gives the view before each action, one per action, and none after the last. The helper appends one harmless
   action (`clear_all_highlights`) at the segment's end, so that "before it" is the view after the last real action.

Point 3 is missing when fewer than two different `parameterId` are left. The acceptance script calls the same function with the current
snapshot and takes for each of the first two parameters its first change.

#### 3.9.3 The count (FR-013)

```js
// rounds: [{ round, errors, missing: [points] }]
export function countRounds(rounds) {
  const verdict = countTrial(rounds.map((r) => ({ round: r.round, errors: r.errors > 0 ? r.errors : r.missing.length })));
  const last = rounds.at(-1);
  return { barRound: verdict.firstValidRound, pasteBacks: verdict.pasteBacks, polishRounds: verdict.polishRounds,
    lastComplete: last !== undefined && last.errors === 0 && last.missing.length === 0,
    meetsBar: verdict.meetsBar };
}
```

`countTrial` stays the only place that knows the limit of six rounds (`specs/krate-demo-phase8/evidence/lane-common.mjs:69-84`).

### 3.10 `evidence/trial.mjs` (new, lane T16)

```
node specs/krate-demo-phase16/evidence/trial.mjs start <data file>
     ... round <reply file> [--with-sentence] | feedback <text file> | finish | confirm | --check   [--trial <record folder>]
```

```js
export function main(argv, seams?): Promise<0 | 1 | 2>;     // seams: { say, today, attempt, makeProject, trialsDir, scratch }
export function settle(recordDir, rules): void;             // makes round.json, trial.json and message.txt what FR-013 says
export function checkRecord(recordDir): string[];           // the problems; [] is a pass. check-acceptance.mjs uses it too
export function confirmationProblem(recordDir): string | null;   // v16-voice.mjs uses it
```

Without `--trial` a command takes the newest attempt of this phase. Two candidates of one date and different plugins give exit 2 and
the option's name.

- **`start`**: data file, its run configuration (`readRunConfiguration` accepts it and `seedProblem` finds nothing, else exit 2), B16's
  record, nothing busy, then the record folder with `mkdir`, which refuses an existing one (exit 2). In the scratch folder it runs `init`,
  copies the run configuration to `<project>/run-configuration.json`, and runs `metadata` and `export-pack`. The trial's rounds are thus
  validated under the configuration A16 uses. It stores the snapshot, the build and the pack listing as Phase 8 does
  (`lane-t8-trial.mjs:745-752`), copies the manual byte for byte, and writes `request.md` and `trial.json`. A failure removes the new folder.
  `metadata` loads the plugin in the host from the phase tree without opening its editor; no window appears.
- **`round`**: `runRound`, then `settle`, then this script's own lines about what to do next. Phase 8's exit codes stay: 2 for a reply
  without exactly one `json` block, with the format reminder.
- **`settle`** can be repeated. It reads every stored round, finds the missing items again from `demo.json` and the stored snapshot, sets
  `polish` by `countRounds` and `missing` in `round.json`, brings `trial.json.rounds` to the same values, and writes the fixed sentence as
  `message.txt` of an incomplete valid round. An interrupted `round` is put right by the next command.
- **`feedback`** (FR-028): refused with exit 2 unless the latest round is complete and at or after the bar round. Stores the file's
  bytes as `message.txt`, sets `feedback: true` in `round.json`, removes `finishedAt` and `confirmation` from `trial.json`. An empty file is
  refused.
- **`finish`**: the last round is complete and has no `message.txt`. Writes `record.md` with the fields Phase 8 has
  (`lane-t8-trial.mjs:89-99`) that apply here: model, how the pack and the manual were supplied, format reminders sent, one attestation per
  round, lessons with their resolutions. Prints the paste-backs, `demoType` and `targetDurationMs` next to the request's fields.
- **`confirm`** (FR-029): prints the outline and the narration texts of the last round and stores
  `confirmation: { demoSha256, at }`. The user types the command after reading; the script asks nothing.
- **`--check`** prints what `checkRecord` finds: everything of Phase 8's check that is not tied to its lanes (`lane-t8-trial.mjs:505-560`):
  hashes, re-extraction of the file from the reply, report and rendering, counts. Then this phase's rules: the version, `request.md`, manual
  hash, `polish`, `missing`, the three kinds of `message.txt` of FR-015, the bar, the last round, the fields of `record.md`, and
  `confirmationProblem`: a record without a confirmation, or with one for another `demo.json` than the last round's, fails. So the user types
  `confirm` before `--check`, and `acceptance.mjs` and `check-acceptance.mjs`, which call `checkRecord`, hold the same bar.
- **The project.** Rounds validate in `<scratch>/<plugin>/trial/<attempt>/project`. If it is gone, it is made again in the same order, the run
  configuration included, when the bundle still has the SHA-256 of the stored `plugin-build.json`, and exit 2 otherwise.
- **`checkRecord` needs no scratch folder**, so it still works in Phase 18.

`trial.json`: `schemaVersion: 1` first, then Phase 8's members plus `dataFile`, `manualUrl`, `finishedAt`, `confirmation`. Phase 8's
`storeRound` keeps the members it does not know, because it writes back the object it read (`lane-t8-trial.mjs:188-193`). `settle`,
`checkRecord` and `confirmationProblem` read the file through `readVersioned` and refuse another or a missing version, both versions named.
`round.json`: Phase 8's members plus `missing: number[]` and `feedback: boolean`; it belongs to `trial.json` and has no version of its own.

### 3.11 `evidence/v16-voice.mjs` (new, lane V16)

```
node .../v16-voice.mjs prepare <data file>
node .../v16-voice.mjs check <data file> <folder>
```

- Both exit 2 and write nothing without a confirmation for the last round's `demo.json` (`confirmationProblem`), or when the data file's
  `demoFile` is another file.
- `prepare` runs `krate-demo narration-script` on the trial's project into the scratch folder. With an earlier record of the same plugin it
  lists only the entries whose ID or text changed, and names the files that are kept (FR-030).
- `check`: the folder must exist, be outside the repository and `F:/tmp` by real path (`isInside`, `src/project/paths.ts`), and hold
  exactly one accepted file per narration entry (rules and form of `specs/krate-demo-phase14/evidence/u14-record.mjs:12-22`). An unchanged
  entry must have its recorded hash. Then `krate-demo import-voice` runs on the trial's project, so the application itself reads each file.
- Record `records/lane-v16-<plugin>/record.json`:
  `{ schemaVersion: 1, lane, plugin, head, demoSha256, trialRecord, pass, files: [{ narrationId, text, name, bytes, sha256, durationMs, kept }] }`.
  Never the folder: it goes through `redactor(folder, '<voices>')`, the application's output included.

### 3.12 `evidence/acceptance.mjs` (new, lane A16)

```
node specs/krate-demo-phase16/evidence/acceptance.mjs <data file> --voices <folder>
node specs/krate-demo-phase16/evidence/acceptance.mjs <data file> --judge
```

```js
export const PLANNED;                                  // check ID to title; an ID starts with its step, "s3.confirmed"
export function collectFacts(projectDir, inputs, app): Promise<ProjectFacts>;   // reads files only, starts nothing
export function projectState(projectDir, app): Promise<{ runs, sessions, replay }>;   // for the regeneration checks, reads files only
export function evaluate({ project, copies, ran }): { id, pass, detail }[];   // pure: every check of FR-020 to FR-023
export function framePair(log, change, frameTimesMs);  // { beforeIndex, beforeMs, afterIndex, afterMs } | { problem }
export function judgementMarkdown(pairs); export function parseJudgement(text);
export function verdictOf(record, judgement);          // 'failed' | 'pending-judgement' | 'passed'
export function main(argv, seams?): Promise<0 | 1 | 2>;
```

Three parts, so that SC-011 can break real files without a plugin, a host or FFmpeg:

- **`collectFacts`** reads a project folder and nothing else: the manifest with `status`, `trace` and `provenance`; `demo.json`; the project's
  `run-configuration.json`; the narration script; each voice with its record; the importer's `readiness`; every run record
  (`readRunRecord`, `src/engine/jobs.ts:498`); and for **each segment of `demo.json`** the execution log through the application's own reader:
  build, host, demo hash, every action, every upload with its result, the capture record with its outcome and checks, the cleanup. The list of segments
  comes from the demo file, not from the folders, so a segment without a log is a fact (`log: null`), not a gap. `inputs` holds the data
  file, the trial's and V16's records and the binaries' hashes, against which `evaluate` compares.
- **`projectState`** gives the entries of `execution/runs`, their host sessions, and the hash of every replay artifact from the manifest
  **and** from the disk. `main` takes it before and after each change in the copy: `copies = { voice, text, segment }`, each
  `{ before, after, readiness }`.
- **`ran`** holds only what child processes said: the commands with exit code, start and end, the two lint runs, the host processes before
  and after, `checkVideo`'s result, the frame times and the extracted frames, the comparison of the listings.

**Preconditions (exit 2, nothing written):** data file with no null member; its run configuration accepted by `readRunConfiguration`, and
`seedProblem` finds nothing; B16's record usable and its binaries the ones the data file names; the trial's `checkRecord` empty and `demoFile`
byte for byte its last round's; V16's record passed and for this file; every voice file present with its hash and no other matching file;
desktop unlocked and `busyMachine` quiet (as in `lane-c14.mjs:310-314`); FFmpeg found by the application's own `locateTools`; the
one-segment edit changes the value the file has; the narration edit changes the text.

The seed is a precondition because every `run` opens the editor, which starts a live update check when no recent one is stored
(`plugins/profundum/src/controller/controller.cpp:965-968`, `plugins/shared/src/update/update_checker.cpp:35-45`): an outbound network call.
Lanes C12 and C14 refuse for the same reason (`lane-c12.mjs:693-698`, `lane-c14.mjs:326-331`).

**The checks:**

| ID | Evidence |
|---|---|
| `gate.no_ai` | Both runs of `tools/lint-demo-no-ai.js` exit 0; dependency maps equal those at the phase base (`git show <base>:apps/krate-demo/package.json`) |
| `gate.planted`, `gate.restored` | FR-022: exit 1 three times, no host started, no run folder; then exit 0 |
| `cmd.all`, `cmd.preview_first` | Every command of the workflow table ran; `preview` ended before `export` started and its video exists |
| `s1.manual` | `provenance` of the manifest (`trace`, `src/project/trace.ts:89`) equals the trial's manual hash and a non-empty model |
| `s2.build` | Every log's `pluginBuild.bundleSha256` equals `bundleSha256(<bundle>)` (`src/metadata/bundle-hash.ts:43`), `host.exeSha256` the host's hash |
| `s2.seeds` | The project's `run-configuration.json` has the hash of the data file's; every run record names that hash (`runConfigurationSha256`), and every entry of its `hostSessions` has a record that holds each configured seed with `sha256Before` equal to `sha256After`, as Phase 10 SC-016 asks (`src/host/types.ts:333`) |
| `s3.parameters` | At least two different parameters with `status` `ok` and `after.confirmed` |
| `s4.frames`, `s4.input` | Two frame pairs exist. `node --test apps/krate-demo/host/tests/host-source-rules.test.mjs` exits 0 |
| `s5.midi` | Actions `ok`; each upload that carries one has a result with `accepted` at least the note events of its actions (counted in `actions[].midi`); capture check `audio` passed and its message ends `audible where expected` (`src/capture/verify.ts:506-507`); `demoSha256` is the acceptance file's |
| `s6.capture` | Every segment's capture record is `completed`, every check passed |
| `s7.script`, `s8.voice` | One entry per narration, with the file's texts; one imported file per narration, with V16's hashes |
| `s9.video` | `preview` and `export` exit 0; `checkVideo` (`src/assembly/check.ts:105`) passes; duration at least the content's length |
| `fit` | No `does_not_fit`; `needs_rerecording` recorded once more and then `fits` |
| `artifacts`, `trace` | Twelve kinds, all `current`, each with a hash and the inputs of its rule (`src/project/kinds.ts:49-142`); trace stored |
| `regen.voice`, `regen.text`, `regen.segment`, `regen.gate` | FR-023, FR-022 in the copy. For the first two `execution/runs` has the same entries as before (`src/engine/jobs.ts:35`) and no host was started |
| `cleanup` | Every log's cleanup steps done; no `krate_demo_host.exe` that was not there before |
| `system` | `compareListings` says identical |

**The frame pair.** Media time of a sample: `sample * 1000 / sampleRate + preRollOffsetMs` with the absolute sample, the rule of
`src/capture/verify.ts:251-254` and `src/assembly/timeline.ts:71`. The change starts at `started.absoluteSample` of its action record,
so a hold before it is included. It ends `endMs - startMs` later: a hold never lies inside a running transition
(`src/validator/timeline.ts`, `HoldPoint`).

- **Frame times** are the recording's own timestamps, from the application's probe (`createMediaProbe(...).frameTimesMs`,
  `src/capture/seams.ts:127-166`; ffprobe's `best_effort_timestamp_time`). A frame's time is never its index divided by the frame rate
  (`src/capture/verify.ts:11`), so a gap in the recording moves nothing.
- **Before:** the last frame before the change **minus one frame period** (`1000 / capture.configuration.frameRate`), the reference rule of
  `src/capture/verify.ts:338-343`: the pre-roll offset aligns only to one frame either way, so a frame stamped just before the change can already
  show the new value. **After:** the first frame at or after 500 ms after the change's end.
- **Problems, never a guess:** no such frame, a frame before that is more than `LEAD_MS` ahead of the change, or a frame after that is more than
  `AFTER_MS + TAIL_MS` behind its end. The recording has a gap there, and FR-014 says nothing about what that frame shows. At 60 frames per second,
  the recorder's default (`src/capture/configuration.ts:27`), both frames lie well inside the window of section 3.9.2.
- **Extraction** takes exactly the frame at that index of the list: `-i <video> -vf select=eq(n\,<index>) -frames:v 1 <png>`
  (https://ffmpeg.org/ffmpeg-filters.html, `select`: `n` is "the (sequential) number of the filtered frame, starting from 0"). `-ss` is not used:
  it counts from the file's start time and not from the timestamp (https://ffmpeg.org/ffmpeg.html, `-seek_timestamp`), and section 1.1's trial got
  another frame with it. Each index and timestamp goes into the record beside the PNG's hash.

**`judgement.md`** has a section per pair with both file names and hashes, the parameter, the two values, and the two questions of SC-015
with an empty `Answer:` line each. `--judge` accepts `yes` and `no` only. It checks the frames' hashes and the record's `pending-judgement`,
starts nothing, and writes the verdict into `result.json`.

**The replacement voice** is the user's file plus 1000 ms of silence, made as `lane-c14.mjs:554-565` does: `apad=pad_dur=1000ms`
(https://ffmpeg.org/ffmpeg-filters.html, `apad`: "Specify the duration of samples of silence to add"). It takes the segment with the most
freeze time left: `points * 3000 ms - missingMs`, from the importer's `fit`.

Record: `records/lane-a16-<plugin>/`: `result.json`, `frames/*.png`, `judgement.md`, `trace.json`, `logs/`. `result.json` holds `plugin`,
`demoSha256` and `video: { file, bytes, sha256 }` beside the checks. The project and all media stay in
`F:/tmp/krate-demo-phase16/<plugin>/lane-a16/`. The listings are covered by `.gitignore` (`records/lane-*/listing-*.json`). `--judge` takes the
data file only for its `plugin` and so finds the right record; nothing else in the file is read.

### 3.13 `evidence/lane-b16-build.mjs`, `lane-u16.mjs`, `check-acceptance.mjs`

- **`lane-b16-build.mjs <data file>`**: `checkInstallsOff(PHASE_TREE/CMakeCache.txt)`, then `cappedBuild(PHASE_TREE, [<target>,
  'krate_demo_host'], log)` and `warningCheck` (`specs/krate-demo-phase11/evidence/lane-b11-build.mjs:110-115`), then the hashes. The target is the
  bundle's file name without `.vst3`, here `Profundum`; CMake refuses a name it does not know. So this script names no plugin either. Record:
  `{ schemaVersion: 1, lane, plugin, head, phaseBase, pass, binaries: { host, plugin: { path, bytes, sha256 } }, build, warnings }`.
- **`lane-u16.mjs <data file>`**: takes A16's passed record of that plugin, checks the video's hash, prints its path and the six questions, and
  writes `records/lane-u16-<plugin>/record.json` with `plugin`, `videoSha256`, `answers: null` and `keptCopy: null`. The main loop fills in the
  user's answers. A record with answers for the same video is not overwritten (exit 2).
- **`lane-u16.mjs <data file> --keep <folder>`** (FR-034): folder rules by real path, copy with `fs.cp`, then `listTree`-like comparison of
  path, size and SHA-256. On success `keptCopy: { files, bytes, checkedAt }`. Output and record go through `redactor(folder, '<keep>')`.
- **`check-acceptance.mjs`** exports `acceptanceProblems(text, { read, exists, checkTrial })`. `acceptance.md` has three tables with fixed row IDs:
  `S1` to `S10`, `G1` to `G13`, `D1` to `D7` (the seven clauses of roadmap :1676-1683; `D1` is marked "outside the application"). Each row has a
  claim and at least one link.
  - A cited lane record is read through `readVersioned` and must have `pass: true`; U16's needs six times `yes`; a trial folder must pass
    `checkRecord`, the confirmation included. `G1`, `G2`, `G4`, `G5` must cite the trial, `S10` must cite U16. Any other cited file must exist.
  - **The records belong together.** The trial and the records of V16, A16 and U16 must each be cited, for one plugin. `demoSha256` of V16 and of
    A16 equals the SHA-256 of the trial's last `demo.json`. U16's `videoSha256` equals `video.sha256` in A16's `result.json`. So an A16 that was
    repeated without a new U16 leaves step 10 open: six old answers are about a video that is no longer the result.

### 3.14 Threads

There is no new native code. The application's part runs on Node's main thread. The scripts start child processes: the CLI, which starts
`krate_demo_host.exe` and FFmpeg as in Phases 10 and 15. Which host thread does what is as Phase 5 built it.

### 3.15 Error model

| Where | Exit code | Meaning |
|---|---|---|
| The application | 0, 1, 2, 4, 6 | Unchanged. The refusals of section 3.2 and 3.3 stay exit 1 on stderr |
| `krate-demo.cmd` | as `main.ts` | Passed through |
| Every script | 0 | Passed |
| | 1 | A check failed, or a judgement is still open |
| | 2 | Usage or a failed precondition; nothing started, nothing written, the earlier record stays |

A script prints one line per check and one last line `<lane>: PASS n/n checks`, `<lane>: FAIL <ids>` or `<lane>: refused: <why>`. A check
that could not be made counts as failed (`checkList`, `specs/krate-demo-phase15/evidence/lane-common.mjs:109`).

---

## 4. Contracts

No contract of the application changes: not the demo file, catalog, metadata, report, execution log, capture record, voice record, assembly,
manifest, run or render configuration. So `FORMAT.md`, its examples and the `contracts/` tests do not change.

### 4.1 Acceptance data file, version 1 (evidence)

`evidence/acceptance-profundum.json`, checked by `readAcceptanceData`. The version is checked first; another one gives
`<file>: schemaVersion 2, this script reads 1`.

```json
{
  "schemaVersion": 1,
  "plugin": "profundum",
  "bundle": "build/krate-demo-probes/VST3/Release/Profundum.vst3",
  "host": "build/krate-demo-probes/bin/Release/krate_demo_host.exe",
  "sidecar": "plugins/profundum/demo/metadata.json",
  "runConfiguration": "specs/krate-demo-phase16/evidence/projects/profundum/run-configuration.json",
  "manual": { "file": "specs/krate-demo-phase16/evidence/projects/profundum/manual.html",
              "url": "https://krateaudio.com/profundum/manual.html" },
  "demoFile": null,
  "trialRecord": null,
  "segmentEdit": null,
  "narrationEdit": null
}
```

After T16: `segmentEdit: { "segmentId", "actionIndex", "member": "value" | "to", "value": 0..1 }` and
`narrationEdit: { "narrationId", "text" }`. Rules: every member present, none unknown; paths are relative to the repository, use `/` and stay inside
it; `plugin` matches `[a-z0-9]+`; `runConfiguration` ends with `/run-configuration.json`, because the application's reader takes the folder.
Phase 18 adds a second file beside this one. `plugin` decides the names of all record and scratch folders, so both can be used on one build, one
after the other or in turn.

### 4.2 Records

| Record | Version | Written by | Version checked by |
|---|---|---|---|
| `records/lane-b16-<plugin>/result.json` | 1 | `lane-b16-build.mjs` | `trial.mjs`, `acceptance.mjs`, `check-acceptance.mjs` |
| `records/lane-v16-<plugin>/record.json` | 1 | `v16-voice.mjs` | itself on a repeat, `acceptance.mjs`, `check-acceptance.mjs` |
| `records/lane-a16-<plugin>/result.json` | 1 | `acceptance.mjs` | `--judge`, `lane-u16.mjs`, `check-acceptance.mjs` |
| `records/lane-u16-<plugin>/record.json` | 1 | `lane-u16.mjs`; answers by the main loop | `lane-u16.mjs --keep`, `check-acceptance.mjs` |
| Trial record, `trial.json` | 1, new in this phase | `trial.mjs` | `trial.mjs` (`settle`, `checkRecord`), and through `checkRecord` or `confirmationProblem` also `v16-voice.mjs`, `acceptance.mjs` and `check-acceptance.mjs`. Phase 8's folders have no version, are not changed and are refused here |

Every reader goes through `readVersioned` and names both versions when it refuses.

---

## 5. Dependencies

No npm package is added. Used, at the versions of `package.json`: `vitest` 5.1.2, `typescript` 6.0.3, `ajv` 8.20.0 (the only runtime
dependency). None is a model, speech or MCP library.

| Used | Version | Verified against |
|---|---|---|
| Node.js, type stripping of `.ts` | engines `^24.12.0`, installed 24.23.0 | `package.json`; the application runs this way since Phase 4 |
| Starting a `.cmd` file from a test | Node 24 | https://nodejs.org/docs/latest-v24.x/api/child_process.html, "Spawning .bat and .cmd files on Windows": not executable without a terminal, spawn `cmd.exe` with the file as argument, quote a file name with spaces. `windowsVerbatimArguments`: "No quoting or escaping of arguments is done on Windows" |
| `node --test "<glob>"` | Node 24 | https://nodejs.org/docs/latest-v24.x/api/test.html: glob patterns as final arguments, in double quotes |
| `cmd.exe` batch parameters | Windows | https://learn.microsoft.com/en-us/windows-server/administration/windows-commands/call |
| FFmpeg, ffprobe | 9.1 "Gauss", 2026-11-20 | https://ffmpeg.org/download.html; `-frames`, `-seek_timestamp` https://ffmpeg.org/ffmpeg.html; `select`, `apad` https://ffmpeg.org/ffmpeg-filters.html and `ffmpeg -h filter=apad` |
| Step of a normalised value | vendored SDK | `extern/vst3sdk/pluginterfaces/base/futils.h:92-97` |
| `tools/gen-site.js` with pandoc | repository | Its header :32-34. Once, by the main loop, for the manual page |

---

## 6. Safety design

- **Plugin.** Loaded from `build/krate-demo-probes` by the explicit path of the data file. The host refuses the system VST3 folders. Only the
  lanes T16 and A16 load one. No test does.
- **Installs.** B16 checks that `VSTWORK_COPY_TO_VST3_FOLDER` and `VSTWORK_INSTALL_PRESETS` are OFF in the cache before it builds.
- **Settings.** The host's settings folder is a new temporary one per session, seeded from the project's `run-configuration.json`, which both
  scripts copy there from the data file right after `init`. In tests APPDATA, LOCALAPPDATA, ProgramData, TEMP and TMP point into the test's
  folder. A16 compares listings of the real folders before and after. `tests/test_helpers/scoped_settings_dir.h` is for C++ tests; there are
  none here.
- **No network.** The seed keeps the plugin's editor from its update check during every `run`. T16 and A16 refuse a run configuration without one
  before they start anything, and `s2.seeds` checks afterwards that every session had it and left it unchanged. `metadata` opens no editor.
- **Files.** Tests write to `useTempDir`. Lanes write to `F:/tmp/krate-demo-phase16/`, their record folder and the new trial folder.
  `trial.mjs` never writes into a trial folder that existed before `start`.
- **The user's folders.** `--voices` is only listed and read. `--keep` is written only when it is empty and outside the repository and
  `F:/tmp`, decided by real path, so a junction does not get around it. Neither path enters a record, a log or the output.
- **Private data.** Nothing is sent to an outside service. The trial record holds the model's name, not the user's.
- **The gate.** The planted file goes only to `validate`, `run` and `export`, which must refuse it. `run` refuses before a host starts
  (Phase 10). The script checks that no run folder and no host process appeared.
- **Abort.** The engine clears the schedule, releases notes, stops recorder and host (Phase 10). When a command exceeds its limit, the
  script ends the process tree it started itself. It never ends a process it did not start: a host that is left over fails a check and is
  named by its process ID.
- **Never in a test:** a real host, plugin, recorder or FFmpeg, a bundle build, pluginval, `tools/gen-screenshots.js`, an LLM, the user's
  voice files, a CI trigger. `source-scan.test.ts:168` still lists the only files that may start a process outside `src/host/`; none is added.

---

## 7. Test plan

Vitest cases are the gate (`npm test`). `node --test` cases of the scripts are run by the build agent and are in no gate, as the spec says.
No C++ test changes.

### 7.1 Success criteria

| SC | File and cases | How it is asserted | Lane |
|---|---|---|---|
| 001 | `tests/unit/workflow-chain.test.ts`: "init to export", "run before import-voice" | Exit codes; `status` lines equal the twelve kinds, all `current`; the settings folders are empty; `listTree` of the application folder without `node_modules` before and after | Vitest |
| 002 | same: "the outline and the report", "an invalid file", "more than 200 findings" | Values taken from the demo object; stdout equals `renderReportText(report)`; 200 finding blocks and the number left out | Vitest |
| 003 | same: "a longer voice", "a changed text", "needs_rerecording", "does_not_fit" | `chain.starts.host` and `.recorder` unchanged; `replayHashes()` equal; new video hash or an unchanged listing | Vitest |
| 004 | same: "one segment" | Exactly three stale lines with the segment's key; one session started; other hashes equal | Vitest |
| 005 | same: "a planted error before the first run", "and after the export" | Exit 1 three times; zero starts; unchanged listing; then exit 0 | Vitest |
| 006 | `tests/unit/export-refusals.test.ts`: `it.each(ROWS)`; `assembly-preview.test.ts:271-284` for `preview` | Section 7.2. `preview`'s line for a segment without a recording equals the one `readiness` gives | Vitest |
| 007 | same: "no approval, no publishing" | Every property name of the project schema, recursively; `CommandName`s and options in `usage.ts`; `openProject` refuses a manifest with `approval` | Vitest |
| 008 | `tests/unit/cli.test.ts`: the help case | A table of subcommand and step number; `GUIDE.md`; the words of the outside steps | Vitest |
| 009 | `tests/unit/guide-doc.test.ts` | Section 7.3 | Vitest |
| 010 | `evidence/trial-rules.test.mjs`, `evidence/trial.test.mjs` | Planted records; every missing item, with the files of R6; every condition of section 3.9.2 has its words in the request and in `ITEMS[3]`, from one table; the counts of the spec; exit codes and unchanged folders; a `trial.json` without `schemaVersion` and one with 2 are refused by `settle`, `checkRecord` and `confirmationProblem`; the run configuration is in the project before `metadata`, also when the project is made again | `node --test` |
| 011 | `evidence/acceptance.test.mjs`, `evidence/lane-common.test.mjs` | Section 7.7 | `node --test` |
| 012 | `evidence/check-acceptance.test.mjs` | A full record passes; one row, one file, one failed record at a time; a B16 and a V16 record of version 2; U16's hash of another video; `demoSha256` of V16 and of A16 for another file; records of two plugins | `node --test` |
| 013 | - | `trial.mjs --check` | T16, user |
| 014, 015 | - | `acceptance.mjs`, `judgement.md`, `--judge` | A16 |
| 016 | - | The user's six answers | U16, user |
| 017 | - | `check-acceptance.mjs` | main loop |
| 018 | - | `gate.no_ai` in A16 | A16 |
| 019 | - | `demo-ci.yml`, job `orchestrator-windows`: steps "vitest", "no-ai check", "plugin-names check" | CI, user opens the PR |
| 020 | `tests/unit/launcher.test.ts` | Section 7.4 | Vitest |
| 021 | `evidence/trial.test.mjs`, `evidence/v16-voice.test.mjs` | `message.txt` byte for byte; exit 2 with an unchanged listing; a finished record without a confirmation, and one with a confirmation for another `demo.json`, make `--check` fail | `node --test` |
| 022 | `evidence/v16-voice.test.mjs` | One changed text gives one asked entry; one changed file is refused; V16 for plugin B asks for all of B's entries, changes no byte of plugin A's record, and A's preconditions still hold | `node --test` |
| 023 | `evidence/lane-u16.test.mjs` | Copy, hashes, the three refused folders, a copy changed before the check, no path in output or files | `node --test` |

Only CI proves SC-019. `build-windows` and `test-windows` are not needed: no compiled file changes.

The cases of `trial.mjs` plant their projects with `buildFixtureProject` (`tests/helpers/fixture-project.ts:194`), which Phase 8's
self-test already imports outside Vitest (`lane-t8-trial.mjs:812`). `runRound` starts the real `validate` command there. It needs no host.
The cases of `acceptance.mjs` need logs and capture records that can be read, which that helper does not write; section 7.7 says what they use.

### 7.2 The table of SC-006

`buildAssemblyProject` makes one valid project per row. A row is `{ name, break, artifact, problem, repair, segment? }`.

| Point | Rows | Count |
|---|---|---|
| 1 | demo file: not recorded, missing, modified. Snapshot and report: not recorded, missing, modified, stale each. The demo file has no inputs (`src/project/kinds.ts:50`), so it can't be stale | 11 |
| 2 | build record missing, modified, replaced by another build's | 3 |
| 3 | report with errors, report for another file hash | 2 |
| 4 | log, recording, audio: not recorded, missing, modified, stale each; log unreadable, log of another version, capture record of another version, no capture record, no content range, no latency | 18 |
| 5 | voice: not recorded, missing, modified, stale; its record missing, invalid, naming another WAV; `needs_rerecording`; `does_not_fit` | 9 |
| 6 | a removed segment still recorded | 1 |
| | **Total** | **44** |

A row that an existing case holds with all bars is a comment with file and line instead. At least 30 rows are in the table, cited ones
included. Every row asserts exit 1, the three parts of the message, an unchanged `listTree`, and `fake.callsOf('render')` empty.

### 7.3 `guide-doc.test.ts`

Reads the file with CRLF turned into LF. Splits it at headings, then: ten step headings in order; the four labels and text after each;
`parseCommand` for each `krate-demo ` line in a code block, with placeholders in angle brackets replaced by a word; the request block equals
`REQUEST_LINES`, the sentence equals `PASTE_SENTENCE`; both JSON examples go through `readRunConfiguration` and `readRenderConfiguration` in a
temporary folder, and the first one passes `seedProblem`; the sixteen rows of the spec's table as data, with `seeds` and "network" added to the
row "Configuration files" (R10); no plugin name, from the folder names under `plugins/` except `shared`. The
last check has a positive control: a text with one planted name is found.

It imports `evidence/trial-rules.mjs` with `pathToFileURL`, as `lane-projects-phase12.test.ts:62` imports a lane script.

### 7.4 `launcher.test.ts`

`spawnSync('cmd.exe', ['/d', '/s', '/c', '""<cmd path>" <args>"'], { windowsVerbatimArguments: true, cwd, env })`, the form of
`metadata-bundle-hash.test.ts:39-40`. The folder of `process.execPath` is first on PATH. Cases: `--help`; `status "my project"` from a folder
with a space, with a real empty project made by `createProject`; `status` of a folder that is none; an unknown option. Each compares exit code, stdout and stderr
with `runCliChild` of the same arguments. One more case: `package.json` has no `bin`.

### 7.5 Functional requirements

| FR | Held by |
|---|---|
| 001 | SC-001, SC-014 |
| 002 | SC-002 |
| 003 | SC-003, SC-014 (`regen.voice`, `regen.text`) |
| 004 | SC-004, SC-014 (`regen.segment`) |
| 005 | SC-005, SC-014 (`gate.planted`, `regen.gate`) |
| 006 | SC-008 |
| 007 | SC-006 |
| 008 | SC-007 |
| 009, 010, 011, 031 | SC-009 |
| 012, 013, 014, 015 | SC-010, SC-013, SC-021 |
| 016 | Lane T16's rule in `lanes.md`; `--check` fails on a lesson without a resolution |
| 017, 019, 020, 021, 022, 023 | SC-011, SC-014, SC-015; 019 also SC-022 (two plugins) |
| 018, 033 | SC-010, SC-011 (both scripts free of plugin names, a second data file) |
| 024 | SC-018 |
| 025, 030 | SC-016, SC-022 |
| 026, 027 | SC-012, SC-017 |
| 028, 029 | SC-013, SC-021 |
| 032 | SC-020, SC-009 |
| 034 | SC-023 |

### 7.6 Existing tests that change first (red)

| Test | Change |
|---|---|
| `cli.test.ts:97-98` | The exact lines of `preview` and `export` get their step; the case also asks for every step and `GUIDE.md` |
| `assembly-readiness.test.ts:69-71` | The lines for a missing and a stale voice end with their command |
| `assembly-readiness.test.ts:92` | Two recording lines get the `run` command |
| `assembly-inputs.test.ts:456-467`, `:479-481` | The same for eleven patterns and two lines |
| `engine-narration-seam.test.ts:167` | The voice line gets its command |
| `assembly-preview.test.ts:282` | The pinned line `segment two: it has no current recording` ends with the `run` command |

`narration-readiness.test.ts:43-47` matches parts of the lines and stays green; it gets the command as one more assertion. No assertion is
loosened.

### 7.7 The planted projects of SC-011

`evidence/planted-project.mjs` (test code, new) builds one finished project that passes every check, on `buildAssemblyProject`
(`tests/helpers/assembly-project.ts`), whose logs, capture records and WAVs the application's own readers accept. The snapshot is the fixture
plugin's (`tests/fixtures/demo-files/fixture-reference/plugin-metadata.json`) with a control for its second parameter. That helper leaves out what no
assembly code reads, so the planter adds, through the application's types and readers:

- a demo file with two changed parameters, MIDI in both segments, `demoType` and `provenance`;
- in each log `uploads` with accepted results, `after` with `confirmed`, the actions' `midi`, the host's hash and the `audio` message;
- one run record, from `contracts/execution/fixtures/valid/run-record/completed.json`, with a session that holds the seed;
- `run-configuration.json` with a seed, the narration script written by the application's own function, and `recordAssembled()`.

A case copies the project, breaks **one member of one file, in the last segment** where there is one, records the file again so that only the
planted fault is there, and runs `evaluate` on `collectFacts(...)`. The row names the checks that must fail, and no other may:

| Check | Planted fault |
|---|---|
| `s1.manual` | `provenance` with another manual hash; an empty model |
| `s2.build` | A log of another bundle hash; one of another host hash; no log for the last segment (`s6.capture` and `artifacts` too) |
| `s2.seeds` | No `run-configuration.json` in the project; a session without seeds; a seed whose two hashes differ; a session without a record |
| `s3.parameters` | `after.confirmed` false on the second parameter; its action `failed` |
| `s5.midi` | An upload `refused`; one `not_sent`; one with fewer accepted entries than note events; an `audio` check that passed without "audible where expected"; a failed `audio` check (`s6.capture` too, which asks for every check) |
| `s6.capture` | An outcome that is not `completed`; another failed check |
| `s7.script`, `s8.voice` | A missing entry, a changed text; a voice whose source hash is not V16's |
| `fit` | A voice that needs more time than the recording can be frozen for |
| `artifacts`, `trace` | One kind not recorded; one modified; no trace stored |
| `regen.voice`, `regen.text` | A new folder in `execution/runs`; one changed byte in a replay file; a changed replay hash in the manifest |
| `regen.segment` | A second segment's recording changed; the changed segment's not |
| `cleanup` | One cleanup step that failed |

Checks that rest on child processes get their facts as data: `gate.*`, `cmd.*`, `s4.*`, `s9.video`, `system`, and the exit codes in `regen.*`
and host processes in `cleanup`. One case removes each in turn: a fact that is missing fails its check.

More cases of the two files:

- **Preconditions**, exit 2 and nothing written or started: a run configuration without `seeds`, one whose seeds have no `sessionStartKeys`, a missing
  run configuration, and the spec's cases for voices and versions.
- **`framePair`**: a change just after a frame's stamp takes the frame before that one; a gap in the timestamps; timestamps that do not start at 0;
  a gap that swallows the frame before or after gives a problem.
- **Two data files in turn**: the records of plugin B leave the listing of plugin A's record folders unchanged, `--judge` reads the record of the
  plugin its data file names, and A's preconditions still hold.
- **`runApp`**: `--version` with a `clean` that replaces a word; the log on disk holds the replaced text only. **`runChild`**: a `node -e` child
  that starts a waiting grandchild and exceeds a small `guardMs`: `timedOut` is true and neither process is left.
- **`hostProcesses`**: `hostProcesses('node.exe')` lists a child the test started, as `pid@created`, and no longer lists it after its end; a
  shell that does not exist makes it throw.

These start Node and `pwsh` only: no plugin, host or FFmpeg.

---

## 8. Build integration

### 8.1 `package.json` and configuration

- `package.json`: no script, no dependency, no `bin`. `vitest.config.ts` picks up `tests/unit/**/*.test.ts`.
- `.gitattributes`: `apps/krate-demo/krate-demo.cmd text eol=crlf`; `specs/krate-demo-phase16/evidence/projects/** -text`, because the
  manual is hashed byte for byte and the checkout runs with `core.autocrlf=true`. The trials folder already has `-text`.
- `.gitignore`: nothing. Its lane pattern (`records/lane-*/listing-*.json`, :112) covers this phase's listings, because the plugin's name is a
  suffix of the lane folder and not a folder of its own.

### 8.2 CMake, clang-tidy

No C++, so no CMake target, no clang-tidy target and no scan root changes.

### 8.3 CI and the commit gate

`.github/workflows/demo-ci.yml` does not change: "vitest" finds the new files, and `tools/hooks/guard-ci-gates.js` mirrors the workflow as
before. The workflow's path filter does not name `specs/krate-demo-phase16/`. A later change of `trial-rules.mjs` alone would not start
it, so such a change is made together with `GUIDE.md` or checked by hand with `npx vitest run tests/unit/guide-doc.test.ts`.

### 8.4 Gates per task

- For a task that changes `src/`, `tests/` or `GUIDE.md`: `npm run typecheck`, `npm run lint`, `npx vitest run`, `npm run check:no-ai`,
  `npm run check:plugin-names`.
- For a task that changes `evidence/`: `node --test "specs/krate-demo-phase16/evidence/*.test.mjs"` and
  `node tools/lint-demo-no-ai.js --root specs/krate-demo-phase16/evidence`.
- `npm run test:contracts` is not reached: no contract changes. No C++ test executable is reached, so no `run-gate.js` lane runs. No timing case.

### 8.5 Order of work

Each step starts with its failing test. No agent commits; the main loop does.

1. `records/start.md` with the phase base. The refinements of section 12.1 into `spec.md`. `.gitattributes`.
2. Refusal lines (3.2 with `preview.ts`, 3.3) with the tests of 7.6, then `export-refusals.test.ts`.
3. Help text.
4. `krate-demo.cmd` and `launcher.test.ts`.
5. The options of 3.4, `workflow-chain.ts`, `workflow-chain.test.ts`. A red case here is a defect and gets its own fix (DS1).
6. `trial-rules.mjs` with its tests.
7. `GUIDE.md` and `guide-doc.test.ts`.
8. `lane-common.mjs` with `lane-common.test.mjs`, `lane-b16-build.mjs`, the data file, the run configuration (a copy of the profundum
   reference one, which holds the update-state seed).
9. `trial.mjs`. 10. `v16-voice.mjs`. 11. `planted-project.mjs`, `acceptance.mjs`. 12. `lane-u16.mjs`, `check-acceptance.mjs`, the frame of
   `acceptance.md`.
13. `lanes.md`, `compliance.md`.

Steps 2 to 5 touch different files except `cli.test.ts` (step 3) and can run in any order. Step 7 needs 6. Steps 9 to 12 need 6 and 8.

---

## 9. Plugin-side changes

None. No file under `plugins/` changes: no `editor.uidesc`, no parameter, no state, no `process()`. So the lints for audio-thread
allocations, state paths, editor baseline and block rate are not reached, and there is no screenshots lane. The plugin's default look does
not change. If a trial shows that the catalog is at fault (FR-016), a correction of `plugins/profundum/demo/metadata.json` is data; it
makes B16 run again by its own rule, because it lies under `plugins/`.

---

## 10. Lanes that need the user or the main loop

`evidence/lanes.md` gets one table per lane in the form of `specs/krate-demo-phase15/evidence/lanes.md`. No agent runs a lane.

**Before all of them:** Phase 14's U14 and C14 with the ruling on them, then Phase 15's A15 and U15. At this commit the register of Phase 15 lists
A15 as waiting for U14 and C14. B16, T16 and V16 do not depend on them.

| Lane | What the user does first | Script | Record |
|---|---|---|---|
| Manual page, once | Nothing. Main loop: `tools/gen-site.js --out F:/tmp/krate-demo-phase16/site` with `REPO` set, then commits `profundum/manual.html` as `evidence/projects/profundum/manual.html` | - | the committed file |
| B16 | Nothing. One capped build, alone on the machine | `lane-b16-build.mjs <data file>` | `records/lane-b16-profundum/result.json` |
| T16 | Chooses an LLM. Fills in the request, gives pack, manual and request to a fresh chat, saves each reply whole, sends back only `message.txt`. After `finish` reads outline and narration and types `confirm`; `--check` comes last. No plugin window appears | `trial.mjs` | `specs/krate-demo/trials/<date>-profundum-phase16-<n>/` |
| Data file | Nothing. Main loop fills in `demoFile`, `trialRecord`, `segmentEdit`, `narrationEdit` | - | `acceptance-profundum.json` |
| V16 | Records one file per narration entry into a folder outside the repository and `F:/tmp`, and keeps it | `v16-voice.mjs prepare`, `check` | `records/lane-v16-profundum/record.json` |
| A16 | Unlocks the desktop, turns notifications off, leaves mouse and keyboard alone | `acceptance.mjs <data file> --voices <folder>`, then `acceptance.mjs <data file> --judge` | `records/lane-a16-profundum/` |
| U16 | Watches the video with sound, answers six questions, names a folder to keep the project | `lane-u16.mjs <data file>`, then with `--keep <folder>` | `records/lane-u16-profundum/record.json` |
| SC-017 | Nothing | `check-acceptance.mjs` | its output in `compliance.md` |
| CI | Opens the roadmap's one pull request | `demo-ci.yml` | log lines in `compliance.md`, PENDING-CI until then |

**B16 again** when anything under its paths changed. **A code fix after A16** repeats A16 and U16 only, and `check-acceptance.mjs` fails until
U16 is about the new video. **A "no" in U16** is a question to
the user: the file, the voice or the application (spec, "Restarts"). `F:/tmp` is not cleaned between V16 and the end of U16.

Not needed: pluginval, `tools/gen-screenshots.js`, clang-tidy, the CPU lane.

---

## 11. Risks and mitigations

| Risk | Mitigation |
|---|---|
| The LLM misses the bar because of point 3, the hardest item | The request and the fixed sentence name every condition the script checks, and a test holds the three together. A missing item comes back in the same round. The bar does not move (FR-016): a miss corrects the format text or the catalog |
| The trial accepts a change that nobody can see in the frames, for example a control that is drawn very small | 0.10 of the range is the user's answer to Q4. The main loop looks at the frames; a "no" is a finding about the rule and goes to the user |
| The chain test is slow: ten commands with real hashing and file work | The project is built once per file and copied. The limit per test stays 30 s; a case that comes near it is split, never given a longer limit |
| Another test writes into the application folder while SC-001 compares its listing | Only SC-001 lists it, and tests write to temporary folders. A red result names the path |
| `krate-demo.cmd` changes arguments with special characters | SC-020 covers spaces. The limit with `%` is in the guide |
| `Ctrl+C` through the launcher: Windows may ask about the batch job, and the exit code may differ. **Not tried out** | The guide names `abort` as the way to stop a run and says that `Ctrl+C` through the launcher has not been tried. Only a real `run` could show it: `run --dry-run` returns before the lock and the host (`src/engine/run.ts:169-185`), so there is nothing to interrupt, and a real run records the desktop, which no agent does. If the user tries it in A16's desktop session, before the script starts, the main loop notes the result in `lanes.md` and corrects the sentence |
| The fact collector reads the wrong member, and A16 passes falsely | `collectFacts` runs on planted projects with one broken file member per check (section 7.7) |
| `runRound` belongs to Phase 8 and writes values that are wrong under this phase's count | `settle` puts them right after every command, and `--check` finds a value that is not |
| The importing scripts drift from the modules they import | `loadApp` refuses a missing export by name before anything starts |
| A redacted path is left in some spelling | One function for all output, tested with back slashes, forward slashes, JSON escapes and mixed case |
| The recordings of A16 become worthless through a ruling on Phase 14's or 15's lanes | The order in section 10 |
| The replaced voice or the changed text does not fit | The segment with the most freeze time left is taken; the check's message says that the change is too long, not the application |
| A long unattended run stops halfway | Every command has a hang guard, every check that did not run counts as failed, and nothing is resumed: A16 starts again from its inputs |

---

## 12. Plan decisions

- **PD1** `trial-rules.mjs` is a file the spec's list does not have. Three readers need the same rules, among them a gate test. It is pure.
- **PD2** `runSegmentCommand` lives in `src/narration/readiness.ts`. `src/cli/` may import `src/narration/`, not the other way round.
- **PD3** Several recording problems of one segment stay on one line with one command.
- **PD4** `scripted-capture` gets an additive option instead of a second fake recorder.
- **PD5** The finished chain project is built once per test file and copied.
- **PD6** The manual page is generated once and committed. A page made at run time would need pandoc in Phase 18 and could differ from the one
  the LLM read, which breaks goal 13 and the hash in `provenance`.
- **PD7** `trial.mjs` works out its scratch project from the attempt's name and makes it again when it is gone.
- **PD8** B16's record is judged by the paths it depends on and by the binaries' hashes, not by HEAD.
- **PD9** `acceptance.mjs` separates reading files (`collectFacts`, `projectState`), running child processes (`main`) and judging (`evaluate`).
  Its tests run the reading and the judging on planted projects and start no plugin, host or FFmpeg. Only what a child process says is data.
- **PD10** V16 lets `import-voice` read the files in the trial's project, so an unreadable file is found before the desktop is needed.
- **PD11** `segmentEdit` names segment, action index and member instead of a JSON pointer, so that the script can check that it changes exactly
  one value of one segment.
- **PD12** The scripts' own `*.test.mjs` stay out of the gate, as the spec says. The no-AI check covers them through `--root`.
- **PD13** The plugin's name is a suffix of each lane's record folder and the first folder below the scratch folder. It comes from the data file,
  which every lane script takes as its first argument, `--judge`, `--keep` and B16 included. `check-acceptance.mjs` takes none: it follows the links.
- **PD14** Both frames of a pair are chosen by the recording's timestamps and extracted by their index in the same list, not by a seek.
- **PD15** The request holds every condition of a visible change, also the ones that make it long. A shorter text would leave the LLM to guess.
- **PD16** `trial.json` gets a version, although Phase 8's has none. Phase 18 writes and reads it again.

### 12.1 Refinements of the spec

Written into `spec.md` in step 1 of section 8.5, so that the rows hold them.

- **R1, FR-014 point 3:** "The control is visible from 100 ms before the change until 600 ms after its end, all inside the segment. The frame
  before the change (SC-015) needs the 100 ms. The frame after it is the first one at least 500 ms after the end; it can be up to two frames
  late, so the control stays 100 ms longer." The words "until 500 ms after its end" go.
- **R2, FR-014 point 3:** "No popup that the file opened is open in that time. The walk does not follow popups."
- **R3, FR-014 point 3:** "In that time no other action changes the parameter, and no other action makes its value unknown: no preset load, and
  no set of a parameter that is not automatable."
- **R4, FR-018:** "The demo file, the trial record and both edits are filled in after T16; the trial script needs none of them."
- **R5, FR-018 and "New components":** add `evidence/trial-rules.mjs`, `evidence/planted-project.mjs`,
  `evidence/projects/profundum/manual.html` and `apps/krate-demo/tests/helpers/workflow-chain.ts`. `tests/helpers/scripted-capture.ts`,
  `tests/helpers/assembly-project.ts`, `src/cli/preview.ts` and `assembly-preview.test.ts` are changed; DS1, "Existing repo pieces" and SC-006's
  list of pinned cases name the last two.
- **R6, SC-010:** more planted files for point 3, each reported as missing: a change at time 0; a change while a popup is open; a second
  `set_parameter` of the same parameter 200 ms after the change; a `load_preset` 200 ms after it; a page that is left exactly 500 ms after it; a
  change after a `load_preset` with no set of the parameter in between.
- **R7, FR-012, third point:** "for at least two of the parameters that change, one change that a viewer can see: the page with the parameter's
  control shown from at least 0.1 seconds before the change until at least 0.6 seconds after it, in the same segment, with no popup open, no other
  change of the same parameter, no preset load and no set of a parameter that is not automatable in that time; and the parameter left with a
  clearly visible change from the value it had, which is unknown after a preset load or such a set. The request and the fixed text of point 3
  (FR-014) name every condition the script checks, without a plugin name."
- **R8, FR-018, FR-019, FR-034, SC-014, SC-016, SC-023, the lanes table and "New components":** "The record folders carry the plugin's name:
  `evidence/records/lane-b16-<plugin>/`, `lane-v16-<plugin>/record.json`, `lane-a16-<plugin>/`, `lane-u16-<plugin>/record.json`. Every lane script
  takes the data file: `acceptance.mjs <data file> --judge`, `lane-u16.mjs <data file>`, `lane-u16.mjs <data file> --keep <folder>`,
  `lane-b16-build.mjs <data file>`. A lane for one plugin changes no record of another." SC-011 and SC-022 get the case with two data files in turn:
  "V16's record for plugin B leaves plugin A's record and A's preconditions as they were."
- **R9, SC-015:** "The frame before the change is the last one before the change minus one frame period, because picture and sound are aligned only
  to one frame. Frame times are the recording's timestamps." SC-011 gets the cases of `framePair` in section 7.7.
- **R10, FR-018, FR-020 and FR-011:** "Both scripts copy the run configuration into the project after `init` and before `metadata`. They exit 2,
  with nothing started, when the application's reader refuses it or when it has no seed with `sessionStartKeys`: without one the editor makes an
  update check on the network. Step 2's evidence includes that every host session of every run held each seed, unchanged." The guide's section
  "Configuration files" must also contain `seeds` and "network" (SC-009). SC-011 gets the planted cases: a configuration without seeds, and a project
  without the file.
- **R11, FR-015, SC-013, SC-021:** "`--check` also fails when the record has no confirmation (FR-029), or one for another `demo.json` than the last
  round's." SC-021 gets both cases.
- **R12, FR-027, SC-012:** "The cited records belong together: V16's and A16's demo-file hash is the hash of the trial's last `demo.json`, and U16's
  video hash is the hash of the video in A16's record." SC-012 gets one case for each mismatch.
- **R13, Contracts table and FR-015:** the trial record's version is 1, `schemaVersion` first in `trial.json`; another or a missing version is
  refused by every reader with both versions named (SC-010). The lane records of B16 and V16 are read by `check-acceptance.mjs` too.
- **R14, SC-011:** "Each check of FR-020 to FR-023 that rests on files is run on a planted project whose files break it: collecting and judging
  together. Only facts from child processes are given as data. Where one planted fault breaks two checks by their definition, the case names both."
  Beside it: `runApp`, `runChild` and `hostProcesses` have cases of their own.

No threshold is lowered. R1 to R3 make the trial stricter, at the one point where a weaker rule would fail only in A16, after the user has
recorded the voices, and R7 tells the LLM about it.

---

## 13. Open questions

None for the user. The two rulings still to come, on lane C14 (voice first and its limits) and on lane U15 (the video's defaults), are
taken from the application when the lanes run.

---

## Review notes

Review of 2026-12-25. All fourteen issues were accepted; none was rejected and no threshold was lowered. Where the solution differs from the
proposed one, or goes further:

- **Record folders.** `records/lane-a16-<plugin>/` instead of `records/<plugin>/lane-a16/`. With the proposed form the system listings, which hold
  real paths of this machine, would not match `.gitignore`'s pattern `records/lane-*/listing-*.json` and could be committed. The scratch folder is
  separated too: a second plugin's A16 would otherwise replace the project that the first one's U16 still has to copy.
- **The request.** The hidden conditions were more than popup, second change and preset load. A value is also unknown after a preset in the
  segment's entry and after a set of a parameter that is not automatable. Both texts say so now.
- **R3's window** would have counted a parameter that is not automatable against itself, because its own set is a clear. Only clears by other
  actions count.
- **The frame after the change** has the same alignment error as the one before it. With the old rule a file could leave the page exactly 500 ms
  after the change, as the request allowed, and the frame could show the next page. Hence 600 ms on screen (R1); the frame's own bar of at least
  500 ms stays.
- **Extraction by index** instead of a seek to the frame's timestamp. `-ss` counts from the file's start time, and a trial gave another frame.
- **The planted projects.** `buildAssemblyProject` writes logs without uploads, confirmations or run records, so a planter on top of it adds them.
  A failed `audio` check breaks steps 5 and 6 by their own definitions; that case names both.
- **`Ctrl+C`.** The second of the two proposed ways was taken: the guide names `abort` as the proven way and says that `Ctrl+C` through the
  launcher has not been tried. No lane depends on it.
