# Tasks: Krate Demo Phase 15, Video Assembly

**Spec:** `specs/krate-demo-phase15/spec.md` (DS1 to DS14, FR-001 to FR-071, SC-001 to SC-031, Clarifications of
2026-12-25). **Plan:** `specs/krate-demo-phase15/plan.md` (§0 corrections, §2.1 order of `export`, §3 module design 3.1 to
3.12, §4 contracts, §6 safety, §7 test plan, §8 build integration, §10 lanes, §11 risks, §12 PD1 to PD20, §12.1 R1 to R6).
**Roadmap:** `specs/Krate-demo-roadmap.md` Phase 15; Decisions log (S1 no AI inside, S4 validation is the only gate, Q7
output format, Q9 no publishing).
**Date:** 2026-12-25. **Branch:** `feat/krate-demo`. HEAD at writing: `057371530`.
**Status:** DRAFT task list. Nothing implemented. **Platform:** Windows only (user ruling 2026-12-15).

**THE APPLICATION CONTAINS NO AI.** No task adds a model call, a speech service, an MCP server or a network call. The only
processes this phase starts are the local `ffmpeg` and `ffprobe`.

---

## How to read this file

- Groups run in order. A group marked **[P]** runs its tasks at the same time. Each of its tasks creates new files, fills a
  placeholder module that the scaffold made for it, or edits an existing non-barrel file that no other task of the group
  touches. File lists are pairwise disjoint within a [P] group.
- Every shared-file edit is made in a sequential group: T003 (configuration files, the two barrels `src/assembly/index.ts`
  and `src/narration/index.ts`), T004 (command dispatch, usage, help) and T070 (CI workflow and its gate mirror).
- Each task is the executor's binding instruction: files, the failing test to write first, the implementation, the gate.
  Where `plan.md` holds a signature block, a table, a JSON shape or a PD, the task names it and **that plan text binds the
  task as if copied here**, as amended by the corrections below. The same holds for every bullet of an SC the task proves
  and for its row in plan §7.2. Only T002 changes an FR or an SC.
- **Canonical order: failing test → implement → zero warnings → tests pass.** T003 and T004 freeze every cross-module
  signature with a compiling placeholder body (`throw notImplemented('T0xx')`). After G2 a task writes its test first and
  runs it red (by a placeholder, a missing file or an assertion, never by a type error in a file it does not own).
- Paths are relative to `apps/krate-demo/` unless they start with `specs/`, `tools/`, `plugins/` or `.github/`.
- **No probe** in this phase. **No C++**, so no C++ test executable, no CMake change, no clang-tidy target, no scan root and
  no ODR search. **No `editor.uidesc` change**, so no XSLT. **No demo-file schema change**, so no `FORMAT.md` or example
  change: a task that finds it would need one STOPS AND SURFACES.
- Never commit, never push, never trigger CI. The main loop commits; the user opens the roadmap-wide pull request.

### Preconditions the main loop meets before the build stage

1. **Phase 12's build stage is finished and committed**, or this build runs in a worktree of its own that is merged later.
   At writing, Phase 12 has uncommitted work in this tree, and both phases change `src/cli/{usage,run,help}.ts`,
   `src/engine/jobs.ts`, `src/cli/validation-inputs.ts`, `.github/workflows/demo-ci.yml` and several pinned tests.
2. `specs/krate-demo-phase15/` is committed, or T001 accepts it as untracked (it does).
3. FFmpeg and ffprobe with `libx264`, `libx265`, `aac` and `libass` are on `PATH` (checked at writing:
   `9.1-full_build-www.gyan.dev`). Only T017, T022 (three fixture files) and T040 need them.
4. Lane A15 needs Phase 14's lanes U14 and C14. No build task does.

### Dispatch instructions (read before converting this file into groups)

- **`native_targets`:** EMPTY. **`test_targets`:** EMPTY. **`plugins_touched`:** EMPTY.
- **Parallel groups:** G3, G4, G5, G7 and G8 are `parallel=true`. G1, G2, G6 and G9 are sequential.
- **Gate lanes per group** (`.claude/workflows/krate-demo-phase.js`, chosen from the files): G1: none (`specs/` only). G2 to
  G8: ORCH. G9: TOOL, and as the closing group ORCH too. Files under `specs/` are reached by no gate lane, so T001, T002,
  T036, T071 and T072 run their own checks and quote the last lines.
- **`npm run test:assembly` is in no gate.** T040 runs it, and T072 again if `src/assembly/` changed since.
- **Planned stops** (the task returns **blocked**, having written nothing further): T001 (an unexpected file in the tree, a
  wrong Ajv version, an unexpected name hit); T040 (FFmpeg absent, or a real result that only a changed FR, SC or constant
  could satisfy); any task that needs a frozen signature changed (rule 7), a demo-file schema change, or a path outside
  rule 1's fence.

### Rules every task obeys (a task that breaks one is defective)

1. **Scope fence.** Only these paths change in the build stage:
   - T003 only: `package.json`, `tsconfig.json`, new `vitest.assembly.config.ts`, root `.gitattributes`,
     `src/narration/{index,importer}.ts`;
   - T004 only: `src/cli/{run,usage,help,validation-inputs}.ts`, `src/cli/stubs.ts` (deleted), `src/engine/jobs.ts`;
   - `src/assembly/**`; `src/narration/track.ts`; `src/cli/{assembly-inputs,preview,export}.ts` (new);
     `src/cli/{status,format-status}.ts`;
   - `contracts/assembly/**`; `tests/unit/**`; `tests/assembly-real/**`; `tests/fixtures/assembly/**`;
     `tests/helpers/{assembly-project,assembly-files,fake-ffmpeg,fake-tool-process,random-fit,build-assembly-child,fixture-importer}.ts`;
   - `.github/workflows/demo-ci.yml` and `tools/hooks/guard-ci-gates.js` (T070 only); `specs/krate-demo-phase15/**`.

   **Never:** anything under `plugins/`, `dsp/`, root `tests/`, `extern/`, `cmake/`; `host/`, `fixture-plugin/`,
   `patterns/`, `authoring/`, `src/{host,capture,presentation,metadata,project,validator}/`; any other folder of
   `contracts/`; `eslint.config.mjs`, `vitest.config.ts`, any `package-lock.json`; `tools/lint-demo-no-ai.js`; another
   phase's `specs/` folder; `macos.txt` (the user's file).
2. **Never the user's real setup.** No test loads a plugin. No test writes to a system plug-in folder, `ProgramData` or the
   user's settings. Test projects live under `useTempDir` (`tests/helpers/temp-dir.ts`) with the VST3 roots redirected by
   `stubVst3Roots`, as `buildEngineProject` does. No case mutates `process.env` or `PATH`; an environment is passed as a
   value. Agent scratch goes to `F:/tmp/krate-demo-phase15/`, gate logs to `F:/tmp/gate/`. Nothing is written under
   `F:/tmp/krate-demo-phase14/`.
3. **Never a lane that needs the user or the main loop.** No agent builds a plugin bundle, runs pluginval,
   `tools/gen-screenshots.js`, the CPU lane, a recorder, a real host, a timing measurement or a lane script (other than
   `node --check`). No agent makes, reads or asks for the user's voice files.
4. **No AI, no network.** `dependencies` stays `{ "ajv": "8.20.0" }`. No `fetch`, `node:http(s)`, `node:net`, `node:tls`,
   `node:dgram` or `node:dns` in any file. Under `src/`, `child_process` appears in `src/assembly/ffmpeg.ts` and nowhere
   else new. `RECORDER_ALLOWANCE` stays `[]`. No plugin name in `src/` or in a schema.
   No exported name or path starts with a word `source-scan.test.ts` forbids (`speech`, `prompt`, `approve`, ...).
5. **Semantic, never positional; no input.** Placement is only ever the place of the whole recorded picture. No member names
   a control, a parameter or a place inside an editor (FR-023).
6. **Zero warnings.** `npm run typecheck`, `npm run lint`. No suppression without a reason on the same line. No `.skip`,
   `.only`, `.todo`, `skipIf` or `runIf`. Never a digest over float samples. No media file is committed.
7. **Frozen signatures.** After G2 every export of plan §3's signature blocks and of T003's and T004's lists is frozen. A
   task adds private helpers in its own files freely. A needed change is STOP AND SURFACE, never an edit of another task's
   file. In G8 a red whose cause is a defect in an earlier module is named in the notes, left red and goes to the group's
   gate fixer; only a missing ruling is `blocked`.
8. **One heavy job at a time.** A [P] task runs only light commands on its own files: `npx tsc --noEmit -p tsconfig.json`,
   `npx eslint <its files> --max-warnings 0`, `npx vitest run <its test files and the tests that read what it changed>`,
   `node --test <its .mjs>`. Never `npm ci`, a build or the whole suite (the group's gate runs it). No tool call over 270 s.
9. **Version first.** Every reader of a contract file parses JSON, reads `schemaVersion` alone, and names any value but 1
   with the version found, before Ajv runs.
10. **Name check.** Before adding an exported name, `grep -rnw "<Name>" src tests` shows only the task's own declaration or
    a hit T001 accepted.
11. **Byte-stable files.** New text files are UTF-8 without a byte order mark, LF, one final newline.
12. **Sources are only read.** No code writes to a recording, an execution log, a voice file or `demo.json`.

### Lanes (referenced by every task)

- **Orchestrator lane (ORCH)**, from `apps/krate-demo`: `npm ci`, `npm run typecheck`, `npm run lint`, `npx vitest run`
  (collects `tests/unit/**/*.test.ts` only), `npm run test:contracts`, `npm run check:no-ai`, `npm run check:plugin-names`.
- **Tooling lane (TOOL)**: `node --check` and the self-test of a changed `tools/*.js`;
  `npx --yes yaml@2.6.1 valid < <workflow>`; `node tools/lint-serial-test-runs.js`, `node tools/lint-test-scope.js`,
  `node tools/lint-tidy-scope.js`; `node tools/lint-gate-mirrors-ci.js`.
- **Native lane**: nothing in reach. It builds nothing.
- **Opt-in, agent-run: `npm run test:assembly`** (real FFmpeg on generated recordings, temporary folder only). Never in a
  gate, never in CI, no timing assertion.
- **Lanes no agent runs:** T15, A15, U15 and CI, registered in `specs/krate-demo-phase15/evidence/lanes.md` by T071 only.

### Corrections to the plan made in this list (binding; no FR or SC changes beyond R1 to R6, every assertion kept)

1. **`graph.ts` and `check.ts` are files of their own.** `filterGraph` and `renderArguments` (plan §3.7) go to
   `src/assembly/graph.ts`, `checkVideo` to `src/assembly/check.ts`; `render.ts` keeps `renderAssembly`. `ffmpeg.ts` stays
   the only process starter.
2. **`src/assembly/deps.ts`** holds `RenderFs`, `nodeRenderFs`, `RenderDeps` and `RenderContext`. The plan gives
   `prepareAudio` and `checkVideo` only `RenderDeps`, but both also need the tools, the environment and the stop signal of
   the `RenderJob`. They take a `RenderContext` instead (T003's block). `RenderFs.rm` is recursive and accepts a missing
   path; `RenderFs` satisfies `FsOps` (`src/project/fs-ops.ts:5`), so `writeFileAtomic` takes it.
3. **`audio.plugin[]` gets one more member, `samples`**: the part's length in the mix at 48 kHz. Plan §3.8 defines a part's
   end as `round(ms * 48)` of its absolute end, which cannot be computed from `fromSample`, `toSample` and `atSample`
   alone, and the renderer reads only the assembly (FR-019). Source samples after `toSample` are 0 there.
4. **Unused parameters go.** `layChapters(input)` and `chaptersText(chapters)`: chapters come from absolute times (PD19), so
   `format`, `totalFrames` and `frameRate` would be unused and the lint refuses them. `makeCues` returns `CueText[]` (a cue
   without `narrationSegmentId`, which it does not know); `build.ts` adds the ID.
5. **Test cases split between files for ownership** (every plan §7.2 assertion kept, each in one file):
   - SC-003 in `assembly-same-bytes.test.ts` (T063), because its two processes need the finished command;
     `assembly-build.test.ts` (T030) proves the pure half.
   - `status` cases of SC-004, SC-028 and SC-031 in `assembly-status.test.ts` (T033) on a planted recorded assembly, and
     once more end to end in `assembly-export.test.ts` (T050).
   - What `withAssemblyProject` and `recordingProblems` alone prove in `assembly-inputs.test.ts` (T032).
   - `renderAssembly`'s own half of SC-027 (4 encodes, no picture render) in `assembly-render.test.ts` (T031), the measuring
     half in `assembly-loudness.test.ts` (T022), the command's half in `assembly-failures.test.ts` (T062).
6. **What "changes 0 files" means.** A refusal before the lock compares the full `listTree` (dates included). A refusal after
   the lock was taken compares path, kind and SHA-256 only, since taking and removing `execution/run.lock` changes its
   folder's date. `import-voice-cli.test.ts:84` does the same (`contents()`).
7. **The commands take their seams as a third parameter** (`AssemblyCommandDeps`), as `importVoiceCommand` does. `runCli`
   passes none, so a row that needs the fake FFmpeg calls the command function; every other row goes through `runCli`. No
   option, project file or environment variable reaches the seams.
8. **FFmpeg in gate cases** is found through `KRATE_DEMO_FFMPEG` in the passed environment, pointing at a temporary folder
   with two empty files `ffmpeg.exe` and `ffprobe.exe`. `locateTools` only checks that they exist
   (`src/capture/ffmpeg-recorder.ts:62`); the fake `RunTool` answers and nothing starts them.
9. **`status` prints its "assembly settings not checked" line only when an `assembly-config` is recorded.** Without one there
   is nothing to compare, and the texts pinned by `status-cli.test.ts`, `status-format.test.ts` and `not-recorded.test.ts`
   stay as they are.
10. **The `SIGINT` / `SIGBREAK` handlers are installed and removed by `withAssemblyProject`**, once for both commands (plan
    §3.11 has each command do it).
11. **SC-015's "dependencies are unchanged" is already pinned** by `tests/unit/package.test.ts` ("SC-018 phase 7 adds no
    dependency"). No second case.
12. **`Piece` in `src/assembly/index.ts` shares its name with `src/engine/pieces.ts:14`.** Different modules, never imported
    together. Accepted.
13. **`interfaces.test.ts`: `MARKER_ONLY` would be empty**, and an `it.each([])` proves nothing. The constant and its case go.

### Expected reds, by gate (for the gate reporter)

| Gate after | Expected red | Green from |
|---|---|---|
| G2 | `npm run test:contracts`: the placeholder `contracts/assembly/assembly-contract.test.mjs`, one test failing with `not implemented yet (T010)` | G3 (T010) |
| G3 to G9 | none | |

Any other red is a real red.

---

## Dependency overview

```
G1 (seq)  T001 phase start          T002 R1 to R6 into spec.md
G2 (seq)  T003 scaffold: configuration, src/assembly types and placeholders, narration interface
          T004 scaffold: commands, stubs removed
G3 [P]    T010 contracts            T011 ffmpeg.ts            T012 timeline.ts      T013 cues.ts
          T014 mix.ts               T015 writeTrackTo         T016 fake FFmpeg, hand-made assembly
          T017 real-media helpers
G4 [P]    T020 schemas + configuration   T021 text.ts         T022 audio.ts         T023 graph.ts
          T024 check.ts             T025 assembly-project helper
G5 [P]    T030 build.ts             T031 render.ts            T032 assembly-inputs.ts   T033 status
          T034 real cases: frames, sync, file                 T035 real cases: levels, texts, repeat
          T036 lane scripts
G6 (seq)  T040 real FFmpeg red to green
G7 [P]    T050 export               T051 preview
G8 [P]    T060 SC-001               T061 SC-002               T062 SC-006           T063 SC-003 + SC-014
          T064 SC-029 + SC-030
G9 (seq)  T070 CI workflow + gate mirror   T071 lanes.md + PENDING-CI   T072 closing
          ── main loop: T15; A15 after U14 and C14 ── user: U15, pull request (CI) ──
```

### SC → task map

| SC | Task(s) | Lane | SC | Task(s) | Lane |
|---|---|---|---|---|---|
| SC-001 | T004, T032, T060 | gate | SC-017 | T034, T040 | opt-in |
| SC-002 | T032, T061 | gate | SC-018 | T034, T040 | opt-in |
| SC-003 | T030, T063 | gate | SC-019 | T034, T040 | opt-in |
| SC-004 | T033, T050 | gate | SC-020 | T035, T040 | opt-in |
| SC-005 | T031 | gate | SC-021 | T021 (gate); T035, T040 | both |
| SC-006 | T011, T031, T032, T062 | gate | SC-022 | T035, T040 | opt-in |
| SC-007 | T051 | gate | SC-023 | T036 (script) | T15 |
| SC-008 | T010 | contracts | SC-024 | T036 (script) | A15 |
| SC-009 | T012, T030 | gate | SC-025 | T036 (script) | U15 |
| SC-010 | T012, T030 | gate | SC-026 | T070 (written) | CI |
| SC-011 | T013, T021 | gate | SC-027 | T022, T031, T062 | gate |
| SC-012 | T014, T030 | gate | SC-028 | T033, T050 (gate); T035, T040 | both |
| SC-013 | T014, T022 | gate | SC-029 | T064 | gate |
| SC-014 | T003, T063 | gate | SC-030 | T023, T064 | gate |
| SC-015 | every gate, T072 | tooling | SC-031 | T020, T033, T050 | gate |
| SC-016 | T034, T040 | opt-in | | | |

FR map: plan §7.3, in the files correction 5 names.

---

## G1: Phase start (sequential)

### T001: Tree, phase base, tools, name check

**Files:** new `specs/krate-demo-phase15/evidence/records/start.md`.
**Proves:** the phase base that `phaseBase()` and the comply step read; rule 10's baseline.

No test (a record, not code). From the repository root:
1. **Tree.** `git status --porcelain=v1 --untracked-files=all` prints only lines under `specs/krate-demo-phase15/`,
   `specs/krate-demo-phase14/evidence/records/lane-b14/` and `macos.txt`. Anything else, and above all a changed file under
   `apps/krate-demo/`, `.github/` or `tools/` (precondition 1): STOP AND SURFACE.
2. **Phase base and tools.** `git rev-parse HEAD`. `node --version` is v24.12 or later within 24.
   `node -p "require('./apps/krate-demo/node_modules/ajv/package.json').version"` prints `8.20.0`, else STOP. Record
   `where ffmpeg`, `where ffprobe`, the first line of `ffmpeg -version`, and whether `ffmpeg -encoders` lists `libx264`,
   `libx265` and `aac` and `ffmpeg -filters` lists `ass`, `loudnorm` and `alimiter`. What is absent blocks T017, T022 and T040 only.
3. **Name check.** From `apps/krate-demo`, grep `src` and `tests` for a declaration of every exported name of T003's and
   T004's lists (`grep -rnwE "(interface|type|class|function|const) (<names>)" src tests`). Expected, and accepted:
   `VideoCompositor` (`src/assembly/index.ts`), a private `Size` in `src/capture/verify.ts`, `Piece` in
   `src/engine/pieces.ts` (correction 12), test-local constants `frameAt` and `runTool`. Another top-level export of one name
   in a module that will import both is STOP AND SURFACE.

Write `start.md` with `## Phase base: <40-hex sha>`, `## Starting status`, `## Tools`, `## Name check`, `## Date`.
**Gate:** none (a `specs/` record).

### T002: The plan's refinements R1 to R6 into the spec

**Files:** `specs/krate-demo-phase15/spec.md`.
**Needs:** T001. **Proves:** that the requirement rows, not only the plan, hold what later tasks build.

No test (a document). Write the texts of plan §12.1 **word for word** into the rows it names: R1 into DS7's last bullet and
SC-007; R2 into SC-010; R3 into FR-063 and SC-002; R4 into FR-035, FR-040 and SC-021; R5 into FR-008 and SC-006; R6 into SC-021
and SC-028. Where the plan says "gets that case", write the case from plan §7.2's row in the SC's own style. Mark each added
sentence with `[R1]` to `[R6]`, and add one line per refinement under `## Review notes`. Change nothing else.
**Check:** `git diff --stat` shows only this file; `grep -c "\[R[1-6]\]"` counts at least one hit per number; every changed row
is quoted in the notes.
**Gate:** none (a `specs/` file).

---

## G2: Scaffold (sequential, T003 before T004)

### T003: Configuration files, `src/assembly/` types and placeholders, the narration interface

**Files:** `package.json`; `tsconfig.json`; new `vitest.assembly.config.ts`; root `.gitattributes`; new
`contracts/assembly/assembly-contract.test.mjs` (placeholder); `src/assembly/index.ts`; new
`src/assembly/{errors,constants,deps,compositor,configuration,schemas,timeline,cues,text,build,mix,audio,graph,check,render,ffmpeg}.ts`;
`src/narration/{index,importer,track}.ts`; `tests/helpers/fixture-importer.ts`;
`tests/unit/{interfaces,engine-narration-seam,source-scan}.test.ts`; new `tests/unit/assembly-scaffold.test.ts`.
**Needs:** T002. **Proves:** FR-056's interface, FR-067, FR-060 (package glob), FR-070's constants; SC-014's doc sentence.

**Failing tests first:**
- `interfaces.test.ts` (correction 13): `keyof VideoCompositor` is exactly `component | build | render | staleArtifacts`;
  `keyof NarrationImporter` also has `writeTrackTo`; `assembly` joins the list of components whose doc comment describes the
  built part; `MARKER_ONLY` and its case go. The table `NINE` stays, so the comment still says
  `synchronise and assemble assets` and `Phase 15`.
- `engine-narration-seam.test.ts:279`: the comment contains `draws section titles in a title band of their own`, and does not
  contain `over the picture or inside gaps`.
- `source-scan.test.ts`, own cases: a `child_process` import is allowed at `assembly/ffmpeg.ts` and refused at
  `assembly/render.ts`; `worker_threads` is refused at `assembly/ffmpeg.ts`.
- `assembly-scaffold.test.ts`: `the constants` (each literal value of step 3); `the compositor has its component name and
  three operations`; `an AssemblyError carries its code`; `nodeRenderFs.rm removes a folder with files and accepts a missing
  path` (in a temporary folder).

**Implementation:**
1. **Configuration** (plan §8.1): `test:contracts` gains `"contracts/assembly/*.test.mjs"` at its end; `test:assembly`;
   `vitest.assembly.config.ts` after `vitest.narration.config.ts` with `include: ['tests/assembly-real/**/*.test.ts']`,
   `environment: 'node'`, `testTimeout: 300_000`, `fileParallelism: false`; the `tsconfig` include; the `.gitattributes` row
   beside the other Krate Demo rows. The placeholder contract test holds one `test` that throws `not implemented yet (T010)`.
2. **`src/assembly/index.ts`**, types only, final: plan §3.1's block and
   ```ts
   export interface Size { readonly width: number; readonly height: number }
   export interface Placement extends Size { readonly x: number; readonly y: number }
   export interface Format extends Size {
     readonly frameRate: number; readonly videoCodec: 'h264' | 'hevc'; readonly videoPreset: 'medium' | 'veryfast';
     readonly crf: number; readonly audioCodec: 'aac'; readonly audioRate: number; readonly audioBitRate: number }
   export interface EffectiveSettings {
     readonly openingTitleMs: number; readonly closingCardMs: number; readonly sectionTitleMs: number;
     readonly closingLines: readonly string[]; readonly drawSubtitles: boolean;
     readonly voiceLevelDb: number; readonly pluginLevelDb: number; readonly loweringDb: number;
     readonly targetLufs: number; readonly truePeakDbtp: number;
     readonly output: { readonly size: Size; readonly frameRate: 30 | 60; readonly codec: 'h264' | 'hevc' } }
   interface PieceFrames { readonly fromFrame: number; readonly frames: number }
   interface PictureSource { readonly file: string; readonly sourceFrameRate: number; readonly placement: Placement }
   export type Piece =
     | (PieceFrames & { readonly kind: 'card' })
     | (PieceFrames & PictureSource & { readonly kind: 'run'; readonly sourceFrom: number; readonly sourceFrames: number })
     | (PieceFrames & PictureSource & { readonly kind: 'held'; readonly sourceFrame: number });
   export type TextRole = 'opening_title' | 'section_title' | 'closing_line' | 'subtitle';
   export interface DrawnText { readonly role: TextRole; readonly size: number; readonly x: number; readonly y: number;
     readonly lines: readonly string[]; readonly fromFrame: number; readonly toFrame: number; readonly fadeMs: number }
   export interface CueText { readonly startMs: number; readonly endMs: number; readonly lines: readonly string[] }
   export interface Cue extends CueText { readonly narrationSegmentId: string }
   export interface Chapter { readonly title: string; readonly startMs: number; readonly endMs: number }
   export interface CurvePoint { readonly atSample: number; readonly db: number }
   export interface PluginPart { readonly file: string; readonly sourceRate: number; readonly channels: number;
     readonly fromSample: number; readonly toSample: number;      // source samples, `toSample` not included
     readonly atSample: number; readonly samples: number }        // 48 kHz samples of the mix (correction 3)
   export interface AssemblyAudio { readonly totalSamples: number;
     readonly voice: { readonly file: string; readonly atSample: number }; readonly plugin: readonly PluginPart[];
     readonly joinFadeMs: number; readonly gainCurve: readonly CurvePoint[]; readonly maxStemGainDb: number }
   export interface Assembly { readonly schemaVersion: 1; readonly format: Format; readonly totalFrames: number;
     readonly background: string; readonly files: readonly NamedFile[]; readonly pieces: readonly Piece[];
     readonly font: string; readonly texts: readonly DrawnText[]; readonly cues: readonly Cue[];
     readonly chapters: readonly Chapter[]; readonly audio: AssemblyAudio; readonly settings: EffectiveSettings }
   ```
   `sourceFrames` is the number of source frames a run may show; the last of them is held when the run needs more.
   The doc comment keeps `synchronise and assemble assets` and `Built in Phase 15`.
3. **`constants.ts`**, final: `BACKGROUND '#141414'`, `FONT 'Segoe UI'`, `CRF 18`, `AUDIO_RATE 48000`, `AUDIO_BIT_RATE 256000`,
   `PREVIEW_SIZE 960 × 540`, `PREVIEW_FRAME_RATE 30`, `TITLE_FADE_MS 200`, `RAMP_DOWN_MS 200`, `RAMP_UP_MS 500`,
   `SHORT_PAUSE_MS 1000`, `JOIN_FADE_MS 5`, `MAX_STEM_GAIN_DB 24`, `MAX_ENCODES 4`, `WORK_DIR 'render/.work'`, DS14's table as
   `TEXT_ROLES` (size, characters per line, lines per role), and DS10's default settings.
4. **`errors.ts`**, final: `AssemblyErrorCode` (the eight codes of plan §3.12) and `AssemblyError`; also
   `notImplemented(task: string): Error` until T072 removes it.
5. **`deps.ts`**, final (correction 2):
   ```ts
   export interface RenderFs { writeFile(path: string, data: string | Uint8Array): Promise<void>;
     append(path: string, data: Uint8Array): Promise<void>; rename(from: string, to: string): Promise<void>;
     mkdir(path: string): Promise<void>; rm(path: string): Promise<void> }     // mkdir and rm: recursive
   export const nodeRenderFs: RenderFs;
   export interface RenderDeps { readonly run: RunTool; readonly clock: Clock; readonly fs: RenderFs }
   /** What the steps of one render share. `work` is the absolute work folder. */
   export interface RenderContext extends RenderDeps, Pick<RenderJob, 'projectDir' | 'tools' | 'env' | 'signal' | 'onProgress'> {
     readonly work: string }
   ```
6. **`compositor.ts`**, final: plan §3.1's factory. It delegates to `buildAssembly`, `renderAssembly` and `staleArtifacts`
   with the defaults `runTool`, `systemClock` and `nodeRenderFs`. No later task edits it.
7. **Placeholders** with the exact signatures of plan §3.2 to §3.9 and corrections 1 to 4. Not named in the plan:
   ```ts
   // build.ts
   export function buildAssembly(input: AssemblyInput): Assembly;
   // cues.ts
   export function makeCues(text: string, startMs: number, endMs: number): readonly CueText[];
   export function srtText(cues: readonly CueText[]): string;
   // timeline.ts, text.ts (correction 4)
   export function layChapters(input: AssemblyInput): readonly Chapter[];
   export function chaptersText(chapters: readonly Chapter[]): string;
   // mix.ts
   export interface Interval { readonly fromSample: number; readonly toSample: number }          // `toSample` not included
   export interface StemGains { readonly voiceDb: number | null; readonly pluginDb: number | null }
   /** The decoded file at 48 kHz, interleaved. */
   export type SampleSource = (file: string) => { readonly samples: Float32Array; readonly channels: number };
   export function layPluginParts(input: AssemblyInput): readonly PluginPart[];
   export function voiceIntervals(input: AssemblyInput): readonly Interval[];
   // audio.ts
   export interface PreparedAudio extends Pick<RenderResult, 'loudnessLufs' | 'truePeakDbtp' | 'gainsDb' | 'limiterDbtp'
     | 'encodes' | 'warnings'> { readonly file: string }                                          // relative to the work folder
   export function prepareAudio(assembly: Assembly, ctx: RenderContext): Promise<PreparedAudio>;
   // graph.ts: the recordings of the pieces, each once, in the order of their `-i`
   export function recordingFiles(assembly: Assembly): readonly string[];
   // check.ts
   export function checkVideo(file: string, assembly: Assembly, ctx: RenderContext): Promise<void>;
   // ffmpeg.ts: both throw AssemblyError
   export function requireEnded(end: ToolEnd, what: string): void;       // stalled, stopped, not_started (tool_failed)
   export function requireSuccess(end: ToolEnd, what: string): void;     // the same, and an exit code other than 0 (tool_failed)
   ```
8. **Narration** (plan §3.10): `writeTrackTo` in the interface; the corrected last sentence of the doc comment, word for word;
   the one line in `importer.ts`; in `track.ts` a placeholder `writeTrackTo(projectDir, fit, file, fs)` beside the unchanged
   `buildNarrationTrack`. `fixture-importer.ts` gets the member, `notInFixture` by default.

**Gate (ORCH):** green but the one expected red.

### T004: The two commands in the CLI, the stubs removed

**Files:** `src/cli/{run,usage,help,validation-inputs}.ts`; `src/cli/stubs.ts` (deleted); `src/engine/jobs.ts`; new
`src/cli/{assembly-inputs,preview,export}.ts`; `tests/unit/{cli,metadata-cli,engine-api-types}.test.ts`; any other test that
`npx tsc` shows to name a stub.
**Needs:** T003. **Proves:** FR-001; SC-001's "no stub, no `not implemented`"; the usage half of FR-008.

**Failing tests first:**
- `cli.test.ts`, `metadata-cli.test.ts`: `STUBS` and the stub cases go; the help lines of `preview` and `export` are the two
  texts of plan §3.11, asserted like the others; `no word of the help text says "not implemented"`; both commands: missing
  `<projectDir>`, an extra argument and an unknown option each exit 2 with the command's usage line, and a temporary folder's
  `listTree` is unchanged.
- `engine-api-types.test.ts:88`: `ExitCode` is `0 | 1 | 2 | 4 | 5 | 6`.
**Implementation:**
1. `run.ts`: `isStubName`, `stubLine` and exit code 3 go, with the comment above the type; `OwnCommand` and the dispatch gain
   both commands. `usage.ts`: `PREVIEW_USAGE`, `EXPORT_USAGE`, `CommandName`, `ParsedCommand`, `USAGE`, and both names in the
   branch of `status` and `validate`. `help.ts`: the two lines. `lockHeldLine` and `failureLine` accept `'preview' | 'export'`.
   Extend every union as it is then (Phase 12 may have added members).
2. **Frozen seams.** Both command files parse and print the usage error in final form; the body after it is a placeholder.
   ```ts
   // preview.ts, export.ts
   export function previewCommand(args: readonly string[], io: CliIo, deps?: AssemblyCommandDeps): Promise<ExitCode>;
   export function exportCommand(args: readonly string[], io: CliIo, deps?: AssemblyCommandDeps): Promise<ExitCode>;
   // assembly-inputs.ts: AssemblyCommandDeps, withAssemblyProject and recordingProblems as plan §3.11, and
   export interface ReadyProject {
     readonly inputs: NarrationInputs;                       // the second load, under the lock (PD2)
     readonly importer: NarrationImporter; readonly compositor: VideoCompositor;
     readonly settings: EffectiveSettings; readonly recordings: ReadonlyMap<string, SegmentRecording>;
     readonly tools: RenderJob['tools']; readonly signal: AbortSignal; readonly fs: RenderFs }
   /** One line per removed segment that still has a recorded log (PD4, R3). */
   export function removedSegmentLines(demo: DemoFile, status: StatusReport, projectDir: string): readonly string[];
   export function assemblyInputOf(ready: ReadyProject, profile: AssemblyInput['profile'], fit: NarrationFit,
     narrationTrack: NamedFile): AssemblyInput;
   /** Renders with the `rendering <n> %` lines (plan §3.11). */
   export function renderWithProgress(ready: ReadyProject, paths: Pick<RenderJob, 'assemblyPath' | 'outputPath'>,
     io: CliIo): Promise<RenderResult>;
   /** FR-009's closing lines, then the warnings. */
   export function resultLines(outputPath: string, result: RenderResult): readonly string[];
   ```
**Gate (ORCH):** green but the one expected red. `run-gate-cli.test.ts` stays green: the static graph of
`src/cli/run-command.ts` must not reach the new modules.

---

## G3: Contracts, pure parts, tools [P]

### T010: The two contracts

**Files:** new `contracts/assembly/{render-configuration,assembly}.schema.json`, `contracts/assembly/fixtures/{valid,invalid}/**`;
`contracts/assembly/assembly-contract.test.mjs` (replaces the placeholder).
**Proves:** SC-008; FR-020, FR-021, FR-023, FR-058, FR-059, FR-060; the schema barrier of FR-035 (R4).

**Failing test first** (`node --test`, in the form of `contracts/narration/narration-contract.test.mjs`): both schemas have
draft 2020-12, their `$id`, `schemaVersion` const 1, and are closed at every level under Ajv `strict: true`; every valid fixture
passes; every invalid one fails with exactly the `[keyword, instancePath]` pairs of `invalid/index.json`, and `INVALID_COUNT`
matches; `every limit of FR-059 at its edge` (the two `configuration-edges-*.json`) and one invalid fixture just beyond each;
every `output` value passes, 1280 × 1024, 50 fps and `av1` fail.
**Implementation:** plan §4.1 as it stands; plan §4.2's member table with `audio.plugin[].samples` (integer, at least 1;
correction 3), every nested object closed, every member required, `pieces[]` a `oneOf` over `kind`, frames and samples integers
of at least 0, hashes 64 lower-case hex digits, the path pattern and the line pattern of plan §4.2. `schemaVersion`, `settings`
and `files` as T003's types. The fixtures of plan §4.2's last paragraph, all of them. `assembly-full.json` has consistent
numbers (pieces sum to `totalFrames`, parts inside `totalSamples`), because T016 and T021 read it. No plugin name in a schema.
**Gate:** ORCH. `contract-globs.test.ts` finds the folder.

### T011: `ffmpeg.ts`, the only process starter

**Files:** `src/assembly/ffmpeg.ts`; new `tests/helpers/fake-tool-process.ts`, `tests/unit/assembly-ffmpeg.test.ts`.
**Proves:** FR-054 (no shell), FR-055; SC-006's stall clock (plan §7.2 row "SC-006, stall and stop").

**Failing test first:** every assertion of that row, against the real `createRunTool`:
- fake process and fake clock: the pinned `toolSpawnOptions`; no kill at 59.9 s and `stalled` at 60 s; a report with only
  `out_time_us` restarts the timer, one that does not grow does not; a job without progress output (ffprobe) ends at 60 s; an
  abort kills and gives `stopped`; an already aborted signal starts nothing; `error` and a throwing launcher give `not_started`
  with the message in `stderrTail`; after a kill the promise stays open until `close`; `onFrame` gets each growing `frame`;
  progress text split at any byte reads the same; `stderrTail` keeps the last 4096 characters; no `exit` listener remains;
- `process.execPath` as a real child that prints its process ID (`narration-decode.test.ts:210-271`): after a stall on the
  injected clock and after an abort, `process.kill(pid, 0)` throws `ESRCH` once the promise has resolved;
- `requireEnded` and `requireSuccess`: the code per `ended` value and per exit code, with FFmpeg's last lines in the message.
**Implementation:** plan §3.9. `fake-tool-process.ts` as plan §7.1.
**Gate:** ORCH.

### T012: `timeline.ts`: pieces, canvas, chapters

**Files:** `src/assembly/timeline.ts`; new `tests/helpers/random-fit.ts`,
`tests/unit/{assembly-timeline,assembly-canvas}.test.ts`.
**Proves:** SC-009, SC-010 (with R1, R2); FR-024 to FR-027, FR-029, FR-040, FR-041, FR-064, FR-066 (rectangles).

**Failing tests first:**
- `assembly-timeline.test.ts`: every bullet of SC-009 for 200 seeded random inputs and the fixed case, at 60 and at 30 fps, and
  the length-0 cases of plan §7.2's row that concern pieces and chapters. Expected values are computed in the test from the fit.
  By name also: `a boundary is rounded from its absolute time` (64 segments, no drift in the last), `the first source frame uses
  the pre-roll offset` (three literal offsets, -198.19, -112.85 and -156.4 ms, with the frame worked out by hand), `no source
  frame lies outside the content`, `2016 ms stays 2016 ms in the chapters at 60 and at 30 fps`, and the chapter names (R4): the
  title, the closing card's first line, the segment's ID for an empty title, `pluginId` for an empty opening title.
- `assembly-canvas.test.ts`: SC-010's table with literal expected scales at the three output sizes; the preview rows of R1
  and R2; `960 × 600 gives 1440 × 900 at (240, 90)` and `716 × 448 at (122, 46)` in the preview for all three outputs.
**Implementation:** plan §3.3. `layPieces` and `layChapters` get an input whose titles are already cleaned (`build.ts` does it).
`random-fit.ts` exports `randomAssemblyInput(seed, options)` and `fixedAssemblyInput()`: gaps, holds, lead-in 0 to 5000 ms, up to
64 segments, voices and estimates, recordings of several sizes and latencies, on `seededRandom` (`tests/helpers/capture-frames.ts`).
**Gate:** ORCH.

### T013: `cues.ts`: cleaning, cues, SRT

**Files:** `src/assembly/cues.ts`; new `tests/unit/assembly-cues.test.ts`.
**Proves:** SC-011 (cue half); FR-036 to FR-038, FR-039 (SRT form).

**Failing test first:** the walk of plan §7.2's SC-011 row over 200 seeded random texts (control characters, tabs, line breaks,
double spaces, characters beyond U+FFFF), a 2000-character text, one with a 300-character word and one without spaces. The test
cleans its input itself. No line over 42 code points, no cue over 2 lines, first start and last end equal the interval, cues
touch, times are whole ms. Also: `cleanText` on each class of plan §3.4 by a literal pair (U+0085, U+2028 and U+2029 become
spaces, U+0000 and U+007F vanish, no double space remains); `a sentence end in the second half of a run wins`; `an empty text
gives no cue`; `no surrogate pair is cut`; `srtText` against one literal two-cue file: numbers from 1, `HH:MM:SS,mmm`, LF, no
byte order mark, a time over one hour.
**Implementation:** plan §3.4.
**Gate:** ORCH.

### T014: `mix.ts`: intervals, gain curve, stems

**Files:** `src/assembly/mix.ts`; new `tests/unit/{assembly-gain-curve,assembly-mix}.test.ts`.
**Proves:** SC-012, SC-013 (pure half); FR-042 to FR-045, FR-047, FR-048 (mono half).

**Failing tests first** (own inputs, built in the test with `seededRandom`; T012's helper is not ready yet):
- `assembly-gain-curve.test.ts`: SC-012's bullets by `curveGainAt` at the first and last sample of every interval, for the
  reference timeline and 200 random ones; pauses of 300, 999, 1000 and 5000 ms; a lowering of 0 dB; an interval at 100 ms, whose
  ramp is cut at sample 0 with its value there; an estimate gives no interval.
- `assembly-mix.test.ts`: SC-013's first five bullets, sample for sample within 1e-6; `layPluginParts` places each part by
  `round(ms * 48)` of its two absolute ends, sums over holds without a gap or overlap, and stays at or under `totalSamples`; a
  part whose `samples` asks for one source sample after the content gives 0 there; a block boundary anywhere gives the same
  samples (blocks of 1, 7 and 48000).
**Implementation:** plan §3.8 "Gain curve", "Length", "Plugin stem". `SampleSource` gives 48 kHz samples, so `fromSample` and
`toSample` are converted with `sourceRate`. The voice gets no fade.
**Gate:** ORCH.

### T015: `writeTrackTo`

**Files:** `src/narration/track.ts`; `tests/unit/narration-track.test.ts`.
**Proves:** FR-018 (one implementation).

**Failing test first:** `writeTrackTo writes the bytes buildNarrationTrack writes` (same fit, two paths, equal SHA-256);
`writeTrackTo records nothing` (`project.json` byte-equal, every other file unchanged); `a failed write is track_write_failed,
names the file and leaves the previous one` (the `NarrationFs` seam). Every existing case stays as it is.
**Implementation:** plan §3.10. `buildNarrationTrack` calls it and records.
**Gate:** ORCH.

### T016: The fake FFmpeg and the hand-made assembly folder

**Files:** new `tests/helpers/{fake-ffmpeg,assembly-files}.ts`, `tests/unit/assembly-helpers.test.ts`.
**Proves:** the stand-in that T022 to T024, T031, T050, T051 and G8 rely on.

**Failing test first:** `it refuses stats_file without print_format=json, as FFmpeg does`; `it records every call`; `it writes the
file each kind of call names`; `it answers ffprobe from the assembly`; `a scripted end is returned for the call the test names`
(a failed exit, `stalled`, `stopped`, `not_started`); `a hook can change an input during a call`; `the hand-made folder's files
have the hashes its assembly states`.
**Implementation:**
- `fakeFfmpeg(options)` as plan §7.1: a `RunTool` with `calls`, a script for the `stats_file` answers in order (default: a level
  that needs no second limiter pass, peak under the limit), and a hook per call kind (`plugin measurement`, `voice measurement`,
  `mix measurement`, `limit`, `encode`, `verify`, `resample`, `render`, `probe`, `full decode`, `version`). It reads the assembly
  file under the job's project folder for its ffprobe answer.
- `writeAssemblyFolder(root, change?)`: a project folder that holds only `render/assembly.json` and small media files (float WAVs
  by `floatWavHeader`, stub MKVs), hand-written against plan §4.2, with a card, a run, a held piece, all four text roles, two
  cues, two chapters and two plugin parts. `change` edits the document before it is written, hashes follow.
- **Neither file imports `vitest`** or a helper that does: T063's child process and lane T15 import them in plain Node.
**Gate:** ORCH.

### T017: Generated recordings and the reader of a finished video

**Files:** new `tests/assembly-real/{media,read-back}.ts`, `tests/assembly-real/helpers.test.ts`.
**Proves:** the instruments of SC-016 to SC-022 and SC-028, each with a positive control, before anything uses them.

**Failing test first** (real FFmpeg, 2 s clips, run by the task with
`npx vitest run --config vitest.assembly.config.ts tests/assembly-real/helpers.test.ts`): `every frame number is read back from
the recording itself`; `five colour areas read back within 2`; `the slate check finds the slate before and after the content, and
none inside it`; `a click is found at its exact sample`; `the band reader sees one changed pixel area and no other`; `the tone
reader gives 1000 Hz ± 0.1 Hz and its level`. The end of the file has no slates.
**Implementation:** plan §7.1's last two rows. Recordings are H.264 in MKV with the recorder's own arguments
(`src/capture/ffmpeg-recorder.ts:144`: `yuv444p`, CRF 0), content range and latency as spec "Real FFmpeg" says. FFmpeg comes
from `locateTools(process.env)`; absent tools fail the test with the install hint, never skip it. Decoding is streamed frame by
frame. `media.ts` does not import `vitest` (lane T15 uses it).
**Gate:** ORCH (type check and lint; the gate does not collect the folder). The task quotes the run's last lines.

---

## G4: Parts that need G3 [P]

### T020: Reading the configuration and the assembly

**Files:** `src/assembly/{schemas,configuration}.ts`; new
`tests/unit/{assembly-configuration,assembly-schemas}.test.ts`.
**Needs:** T010, T013. **Proves:** FR-021, FR-058, FR-062's comparison, FR-069, FR-071 (pure half).

**Failing tests first:**
- `assembly-configuration.test.ts`: a missing file gives the defaults, literally (DS10); version 2, a missing version, text that is
  not JSON, bytes that are not UTF-8 and each invalid configuration fixture of T010 give `ok: false` with the pointer, and
  `/sectionTitleMs` once; `effectiveSettings` fills `output` member by member, cleans closing lines, leaves out an empty vendor;
  `changedSettings` names exactly the changed member, `output` as one name, and nothing for a file that repeats the defaults;
  `staleArtifacts`: `none` gives nothing, a changed `closingLines` the assembly and the video, a changed `openingTitleMs` the
  subtitles too, `other_version` (both versions in the reason) and `unreadable` the first two.
- `assembly-schemas.test.ts`: `readAssembly` over T010's fixtures and T016's folder: `readable`, `other_version` with the version
  found, `unreadable` with one line; `requireAssembly` throws `assembly_version` naming both versions, and `assembly_invalid`
  naming the pointer; `assemblyText` is canonical and `readAssembly(assemblyText(a))` equals `a`.
**Implementation:** plan §3.2 and §3.6; the reading order of `src/engine/run-configuration.ts:63`; the Ajv pattern of
`src/engine/schemas.ts`.
**Gate:** ORCH.

### T021: `text.ts`: line breaking, drawn texts, ASS and chapter files

**Files:** `src/assembly/text.ts`; new `tests/unit/assembly-text.test.ts`.
**Needs:** T012, T013. **Proves:** SC-011 (title half), SC-021's gate row; FR-031 to FR-035, FR-039, FR-065.

**Failing test first:** all assertions of plan §7.2's row "SC-021, the right text" that need no whole build (T030 adds the build's):
- `breakLines` by SC-011's walk for 200 random titles of up to 128 characters (24 × 6 and 64 × 2) and closing lines of up to 80
  (40 × 2); 128 times `W`; a text that fits only when each line is filled;
- `layTexts`: one entry per role as the row says, literal positions and sizes at 1080, 1440 and 540; four closing blocks stay in the
  canvas; a 4000 ms title on a 2000 ms segment ends with the segment; `sectionTitleMs` 0, cards of 0 ms and `drawSubtitles` false
  leave out exactly their own texts;
- `escapeAss` on `{`, `}`, `\`, `{\an8}` and `\N`; each text is in `assText` once, as one `Dialogue` line; `PlayResX`, `PlayResY`,
  `WrapStyle: 2` and the font are there; `the time falls in the half frame before the boundary` for every frame 0 to 36000 at 60
  and at 30 fps; `\fad(200,200)` on section titles only;
- `chaptersText` escapes `=`, `;`, `#`, `\`, gives one `[CHAPTER]` per chapter, `TIMEBASE=1/1000`, and equals one literal file.
**Implementation:** plan §3.5.
**Gate:** ORCH.

### T022: `audio.ts`: stems, measuring, limiting, encoding

**Files:** `src/assembly/audio.ts`; new `tests/unit/assembly-loudness.test.ts`, `tests/fixtures/assembly/loudnorm-*.json`.
**Needs:** T011, T014, T016. **Proves:** SC-027 (all but the command), SC-013's last bullet; FR-046, FR-048 to FR-050.

**Failing test first** (fake FFmpeg on T016's folder):
- `readLoudness` on FFmpeg's real output (three fixture files made once with the local FFmpeg by the arguments of plan §3.8: a tone,
  the 192 kHz form, silence with `-inf`), on text that is not JSON, on a missing member and on `"abc"` (each `tool_failed`);
- `over the limit once, then under it: exactly 2 encodes, the second limiter value lower by the excess`; `always over it: exactly 4
  encodes, then peak_over_limit`; a silent plugin stem, a silent voice and both: every gain is finite or null, no gain for the
  silent stem, no loudness warning when both are silent; a stem that needs more than 24 dB gets 24 and a warning; more than 1 LU off
  gives the warning with both numbers;
- `the plugin stem handed to the measurement is the same with a lowering of 0 and of 40 dB` (samples of `plugin.f32` compared);
  `two voices 6 dB apart stay 6 dB apart` in `mix.f32`; the first limit is the true-peak limit minus 0.5 dB; the loudness
  correction runs at most twice;
- arguments: every filter with `stats_file` also has `print_format=json`; only the last measurement reads a peak, and its filter
  starts with `aresample=192000`; the limiter has `level=0:latency=1`; every `-i` has `-protocol_whitelist file` before it; a
  44.1 kHz recording gets one `aresample=48000` call, a 48 kHz one none.
**Implementation:** plan §3.8, steps 1 to 8, in blocks of 1 s, one recording in memory at a time. WAVs by `readWav`
(`src/capture/wav.ts:67`). Files are written through `ctx.fs`; a failed write is `write_failed`.
**Gate:** ORCH.

### T023: `graph.ts`: the filter graph and the render call

**Files:** `src/assembly/graph.ts`; new `tests/unit/assembly-graph.test.ts`.
**Needs:** T010, T016. **Proves:** FR-030, FR-051, FR-052, FR-070 (arguments), SC-030's literal arguments.

**Failing test first:** `renderArguments` equals the literal list of plan §3.7 for one 1080p60 `h264` assembly, for `hevc` 720p30
(`libx265`, `hvc1`) and for a preview (`veryfast`, 30); `each format member changes exactly its own argument` (size, rate, codec,
preset, CRF, bit rate); `no argument names a hardware encoder` (`nvenc`, `qsv`, `amf`, `d3d12va`, `mf`); every `-i` has
`-protocol_whitelist file` and a `-f` before it; `filterGraph` equals one literal graph for T016's assembly; a source rate of
50 stays in the piece's own `fps`; `the graph holds no text of the assembly` (every title, cue and closing line searched);
`a recording used by three segments is one input with one split`; `recordingFiles` gives the order of the `[i:v]` labels.
**Implementation:** plan §3.7, "The filter graph" and "The render call".
**Gate:** ORCH.

### T024: `check.ts`: the finished file

**Files:** `src/assembly/check.ts`; new `tests/unit/assembly-check.test.ts`.
**Needs:** T011, T016. **Proves:** FR-053.

**Failing test first:** a right answer passes; then one wrong fact at a time, each `check_failed` with the measured and the expected
value in the message: a missing audio stream, a second video stream, codec, width, height, `pix_fmt`, `r_frame_rate`,
`avg_frame_rate`, colour space, range, audio codec, rate, channels, each duration one and a half frames off, a missing chapter, a
changed chapter title, a chapter time 2 ms off, a decode that exits 1, one line on the error stream, one frame fewer. A duration
half a frame off passes (2016 ms at 30 fps). ffprobe text that is not JSON is `tool_failed`. `stalled` and `stopped` keep their
own codes.
**Implementation:** plan §3.7 `checkVideo`.
**Gate:** ORCH.

### T025: The test project with recordings

**Files:** new `tests/helpers/assembly-project.ts`, `tests/unit/assembly-project-helper.test.ts`.
**Needs:** T016. **Proves:** the project that T032, T033, T050, T051 and G8 share.

**Failing test first:** a built project's `demo-file`, `plugin-metadata`, `validation-report`, every `execution-log`,
`screen-recording`, `plugin-audio` and `voice-audio` are `current`; `readiness` allows the export; the WAVs read back with the
asked rate, channels and length; the capture record holds the asked size, content range and latency.
**Implementation:** plan §7.1's first row, on top of `buildNarrationProject`. `buildAssemblyProject(root, options)` returns that
project and: `writeSettings(value)`; `editSnapshot(change, { record })`; `replaceRecording(id, 'video' | 'audio', change)`;
`writeLogVersion(id, 'log' | 'capture', version)`; `dropFromLog(id, 'content' | 'latency')`; `recordAssembled()` (a stand-in track,
subtitles, assembly and video recorded through `pm.record`, for `status` cases); `toolsEnv` (correction 8); `io()` with captured
output; `deps(fake, more?)` giving `AssemblyCommandDeps` over a fake FFmpeg; `snapshotOfFiles()` in both forms of correction 6.
The default project has three segments whose starts, holds and voices end at times that are no multiple of 100 ms, one gap, two
holds, a lead-in of 500 ms, and sizes and latencies that differ.
**Gate:** ORCH.

---

## G5: Assembly, renderer, shared command part, status, real cases, lane scripts [P]

### T030: `build.ts`

**Files:** `src/assembly/build.ts`; new `tests/unit/assembly-build.test.ts`.
**Needs:** T012, T013, T014, T020, T021. **Proves:** FR-014, FR-015, FR-020, FR-022, FR-066, FR-068 (data); SC-003 (pure half); the
whole-build parts of SC-009, SC-010, SC-011, SC-012 and of "SC-021, the right text".

**Failing test first:**
- `the same input gives the same text`, and a changed title, setting, recording hash, latency or voice file a different one; the
  text holds no absolute path, no drive letter and no ISO date;
- 200 inputs of `randomAssemblyInput`, both profiles: the schema accepts the result; pieces sum to `totalFrames`; every part, the
  voice and the curve end at or before `totalSamples`; no rectangle meets a band, also with `sectionTitleMs` 0 and `drawSubtitles`
  false; with cards of 0 ms there is no card piece, card text or card chapter;
- the injection case of plan §7.2: `\n`, `\r\n`, U+2028 and `\nDialogue: 0,...` in a title, a section title, a closing line and a
  narration give one `Dialogue` per text, one `[CHAPTER]` per chapter, one SRT block per cue; a segment title of control
  characters only gives no text and the segment's ID as chapter title;
- an estimate gives cues over its interval, no voice interval and no lowering;
- a preview differs from the export of the same input only as SC-007 lists; `settings.output` keeps the export's values;
- `files[]` is sorted, holds each named file once, and holds no other.
**Implementation:** plan §3.6. `cleanText` for the title, segment titles and narrations before anything reads them; the format from
the profile (plan §4.2, "A preview has"); a schema failure is an `Error`, not an `AssemblyError`.
**Gate:** ORCH.

### T031: `render.ts`

**Files:** `src/assembly/render.ts`; new `tests/unit/assembly-render.test.ts`.
**Needs:** T011, T016, T020 to T024. **Proves:** SC-005; FR-012, FR-013, FR-019, FR-054; SC-027's "no picture render".

**Failing test first** (fake FFmpeg on T016's folder):
- SC-005: render once, delete everything the assembly does not name, render again: same calls, same written files; every `-i` in
  every call is preceded by `-protocol_whitelist file` and is relative to the work folder; no argument holds a title, a narration
  text or a closing line; the folder has no `demo.json`, log, manifest or configuration at all in a second case;
- a missing file, a changed file, a path that leaves the project through a junction and a file changed during the render (hook) are
  each `input_changed`; the first three start no tool;
- `peak_over_limit` starts no render call; every failure (tool error, check, stall, stop, failed write, failed rename) leaves the
  previous output byte-equal and no `render/.work`; a failed final rename names the file (`write_failed`);
- a work folder that exists at the start is removed; `onProgress` never goes back and ends at `totalFrames`; the result's fields
  come from the audio step and the version call.
**Implementation:** plan §3.7, steps 1 to 9. The FFmpeg version is the first line of one `ffmpeg -version` call through `ctx.run`.
**Gate:** ORCH.

### T032: `assembly-inputs.ts`: lock, refusals, inputs

**Files:** `src/cli/assembly-inputs.ts`; new `tests/unit/assembly-inputs.test.ts`.
**Needs:** T020, T025. **Proves:** FR-002, FR-003, FR-007, FR-008, FR-009 (texts), FR-028, FR-063; PD2, PD3, PD4.

**Failing test first** (a `work` that the test supplies):
- the order of plan §2.1, steps 1 to 7: with two faults at once the earlier step's message and exit code win, and `work` is not
  called; the lock exists while `work` runs and is gone after it returns, throws or is stopped; another command's lock is never
  removed; a stale lock is recovered with its warning;
- `ready.inputs` is the second load: a snapshot replaced between the two loads is refused;
- `recordingProblems`: for version 2 of a log, version 2 of a capture record, a log that is not JSON, a missing content range, a
  missing latency, a changed MKV, a deleted WAV, a missing log and an unrecorded one, one line each, starting `segment <id>:`, with
  both versions or with artifact and state; three faults in three segments give three lines at once; a changed newer log is named by
  its version, not as `modified`;
- `removedSegmentLines` with the text of plan §3.11;
- the exit code and the printed form of each row of plan §3.12's two tables (`it.each`), `write_failed` included;
- `SIGINT` and `SIGBREAK` through `io.signals` abort `ready.signal`; both handlers are removed at the end;
- `renderWithProgress` prints a line only when the percentage grew by 5 or more; `resultLines` holds path, duration, loudness, true
  peak, three gains, FFmpeg version and each warning, and says `silent` for `null`.
**Implementation:** plan §2.1 steps 1 to 7 and 13, §3.11, §3.12. The lock steps are those of `beginWrite`
(`src/cli/import-voice.ts`, by symbol). A work folder left behind is removed under the lock.
**Gate:** ORCH.

### T033: `status` and the changed settings

**Files:** `src/cli/{status,format-status}.ts`; new `tests/unit/assembly-status.test.ts`.
**Needs:** T020, T025. **Proves:** FR-062, FR-071 (status); SC-004's, SC-028's and SC-031's `status` sentences.

**Failing test first** (on `recordAssembled()`, no render needed): after a changed closing line, after `drawSubtitles: false` and
after a changed vendor in the snapshot the assembly and the video are `stale`, the subtitles `current`, each stale line names the
setting, and the `summary:` counts move by exactly that many; after a changed `openingTitleMs` all three; a configuration that
repeats the defaults changes no line; a recorded assembly of version 2 and one that is not JSON make the first two `stale` with the
reason (both versions for the first); an earlier reason stays in the text; `missing` and `not-recorded` stay; an invalid
configuration and an unreadable snapshot give exactly one line `assembly settings not checked: <reason>`, unchanged states and
exit 0; no recorded assembly gives no such line (correction 9); `listTree` is unchanged in every case.
**Implementation:** plan §3.11, the `status` bullet, and PD13. Existing `status` tests stay as they are.
**Gate:** ORCH.

### T034: Real cases: frames, synchronisation, file, colour

**Files:** new `tests/assembly-real/{frames,sync,file}.test.ts`, `tests/assembly-real/project.ts` (the shared synthetic project).
**Needs:** T017; types of T003. **Proves:** SC-016, SC-017, SC-018, SC-019 (green in T040).

**Failing tests first:** this task writes tests only. Every sentence of the four SCs, as plan §7.2's rows say, through
`createVideoCompositor()` with real tools and hand-made fits (no importer, no command):
- `frames.test.ts`: the expected source frame is computed in the test by plan §3.3's formula, not read from the assembly; at least
  99 % exact and never off by more than 1; `with the latency set to 0 the same check fails`; slate check 0 and its control ≥ 1;
- `sync.test.ts`: clicks within 16.7 ms, subtitle band first and last frame, SRT by ffprobe to 1 ms; the second project with 44.1 kHz
  stereo, 48 kHz mono and 96 kHz stereo;
- `file.test.ts`: ffprobe facts, full decode, `moov` before `mdat`; `hevc` 720p30; a preview; colour areas within 4.
`project.ts` renders each project once per test file and shares the result.
**Check:** `npx tsc --noEmit -p tsconfig.json` and eslint on the files. They cannot run before T030 and T031 have landed.
**Gate:** ORCH (type check and lint).

### T035: Real cases: levels, texts, two renders

**Files:** new `tests/assembly-real/{levels,texts,repeat}.test.ts`, `tests/assembly-real/tones.ts`.
**Needs:** T017; types of T003. **Proves:** SC-020, SC-021 (frames), SC-022, SC-028 (frames) (green in T040).

**Failing tests first:** tests only. Every sentence of the four SCs, as plan §7.2's rows say, with R6's limit of 8 of 255:
- `levels.test.ts`: loudness and true peak by `loudnorm` in its **default** mode; tone level under speech 12 ± 0.5 dB lower; target
  -20; more than 24 dB prints the warning; the impulse stays on its sample in the limited audio;
- `texts.test.ts`: chapters within 1 ms with `=`, `;`, `#`, `\`, `é` and `{\an8}` in the titles; cards, section titles, subtitles,
  the 128 `W` title and the bands; SC-028's export and preview with `drawSubtitles` false, SRT byte-equal;
- `repeat.test.ts`: equal facts, loudness within 0.1 LU, smallest PSNR of any frame at least 45 dB.
It does not import `project.ts` of T034.
**Gate:** ORCH (type check and lint).

### T036: Lane scripts

**Files:** new `specs/krate-demo-phase15/evidence/{lane-common,lane-t15-speed,lane-a15,lane-u15}.mjs`.
**Needs:** T016, T017. **Proves:** SC-023, SC-024 and SC-025 can be run; none is run here.

No gate reaches `specs/`. **Check (own):** `node --check` for each file;
`node tools/lint-demo-no-ai.js --root specs/krate-demo-phase15/evidence`; quote both.
**Implementation:** plan §10, each script in full. `lane-common.mjs` re-exports what it needs from
`specs/krate-demo-phase14/evidence/lane-common.mjs` and sets this phase's `RECORDS_DIR` and `F:/tmp/krate-demo-phase15`. No
arguments; exit 0, 1 or 2; last line `<lane>: PASS n/n checks`; one record per run, replaced as a whole.
- `lane-t15-speed.mjs`: `busyMachine()` first (exit 2). Project of 7 generated recordings of 8 s at 1.2 Mbit/s or more (measured and
  recorded) in the scratch folder, through `tests/assembly-real/media.ts` and the project helpers. If a helper needs `vitest`, the
  script builds the project in a child `vitest` run and says so. Then one `preview` and one `export` as child processes of
  `src/cli/main.ts`, wall clock against 25 % and 100 % of the video's length. Never changes a bar.
- `lane-a15.mjs`: exits 2, naming what is missing, without lane C14's folder, `u14-voice-folder.json` or matching source hashes.
  Copies the `voice_first` project, `import-voice`, hashes, `preview`, `export` twice (the second says "up to date"), SC-024's
  checks, the cross-correlation by a small FFT inside the script. Reads the user's folder, never writes there.
- `lane-u15.mjs`: prints the two video paths with hashes, checks them against lane A15's record, prints the six questions.
**Notes returned:** "deferred to the main loop at close: run `lane-t15-speed.mjs`; run `lane-a15.mjs` after U14 and C14; run
`lane-u15.mjs` after A15".

---

## G6: Real FFmpeg (sequential)

### T040: `npm run test:assembly` red to green

**Files:** `src/assembly/**` (fixes only); `tests/assembly-real/**` (defects of a test only, never a bar or a case removed);
the unit test that pins a corrected argument; `F:/tmp/krate-demo-phase15/test-assembly*.log` (scratch).
**Needs:** G5 with a green gate. **Proves:** SC-016 to SC-022, SC-028 (frames) with the real FFmpeg.

The failing tests are T034's and T035's. Run one file at a time in the background with the output in a log
(`npx vitest run --config vitest.assembly.config.ts tests/assembly-real/<file>.test.ts`), nothing heavy beside it, no tool call over
270 s. Read the log, fix the cause in `src/assembly/`, run that file again only.
- A fix that changes an argument or a formula first changes the unit test that pins it.
- A difference between the fake and the real FFmpeg is also fixed in `tests/helpers/fake-ffmpeg.ts`, with a case in
  `assembly-helpers.test.ts`.
- FFmpeg absent, or a result that only a changed bar, CRF, default or SC could satisfy: **blocked**, with the numbers.
- When all are green, one full `npm run test:assembly`. Quote its summary, the measured values (share of right frames, largest click
  error, loudness, true peak, smallest PSNR) and its wall clock in the notes.
**Gate:** ORCH.

---

## G7: The commands [P]

### T050: `export`

**Files:** `src/cli/export.ts`; new `tests/unit/assembly-export.test.ts`.
**Needs:** T030 to T033, T025. **Proves:** SC-004, SC-031, SC-028 (gate half); FR-004, FR-006, FR-010, FR-011, FR-062, FR-071.

**Failing test first** (real project, real importer, fake FFmpeg):
- SC-004 in full: track missing at the start; afterwards track, subtitles, assembly and video are `current`; the order of writes and
  records from the call log is FR-010's; the second `export` makes 0 tool calls, prints `up to date`, exits 0 and leaves the video's
  hash; a changed closing line gives exactly 1 render call; recordings, logs, voices and `demo.json` keep their hashes;
- `status` before the second render, after each changed setting, as plan §7.2's row says, end to end through `runCli`;
- after `drawSubtitles: false`: the SRT file is byte-equal and still `current` after the export;
- SC-031: the recorded assembly replaced by version 2, then by text that is not JSON: `export` exits 0, overwrites it and renders
  exactly once; the renderer given the version 2 file refuses and names both versions;
- an assembly that is current with a missing video renders; a failed render leaves the assembly recorded and the next `export`
  renders again.
**Implementation:** plan §2.1 steps 8 to 12. The SRT file and the assembly by `writeFileAtomic` over `ready.fs`, each only if its bytes
differ or it is not `current`; `pm.record` in the order track, subtitles, assembly, video.
**Gate:** ORCH.

### T051: `preview`

**Files:** `src/cli/preview.ts`; new `tests/unit/assembly-preview.test.ts`.
**Needs:** T030 to T032, T025. **Proves:** SC-007 (with R1); FR-005, FR-014 to FR-018.

**Failing test first** (real project, real importer, fake FFmpeg): `project.json` and every recorded file keep their hashes; `status` is
the same text; only `render/preview.mp4`, `render/preview-assembly.json` and `render/preview-narration.wav` are new. The members of
the preview's assembly are compared one by one with those of the export's assembly of the same project (built through
`buildAssembly`, not through T050): `chapters`, `cues`, `settings` and `audio` without the voice file's path are equal, sizes,
positions and lengths by SC-007 with R1. A segment 5000 ms short of its narration shows a held piece of 150 frames. With a missing,
a stale and an unusable voice, `preview` exits 0, the narration is an estimate, and the export refusals are printed after the path.
With no voice at all the track is written and silent. A missing recording: exit 1, the segment named, nothing written.
**Implementation:** plan §2.1's last paragraph: `readiness`, `previewAllowed`, `fit`, `writeTrackTo`, build, `writeFileAtomic`,
render, result lines, then `exportRefusals` and the removed-segment lines. It records nothing.
**Gate:** ORCH.

---

## G8: Command cases across modules [P]

These tasks write tests. They change no file of `src/` (rule 7, last sentence).

### T060: SC-001, the command table

**Files:** new `tests/unit/assembly-cli.test.ts`, and only for a wrong text of this phase's own `cli.test.ts` rows, that file.
**Needs:** G7. **Proves:** SC-001; FR-001 to FR-003, FR-007 to FR-009, FR-058.

One `it.each` row per command and case: no validation report (1, names `krate-demo validate`), invalid report (1), live lock (6),
unreadable lock (6), FFmpeg missing (1, the install hint), bad configuration (2, the pointer), extra argument (2, the usage line).
Each through `runCli`, with the exit code, the message and an unchanged project (correction 6). A stale lock: recovered, exit 0
(command function with the fake). `a successful run prints every item of FR-009`, both commands, at least one `rendering <n> %` line
before them. `no test file pins a stub`: no `tests/unit/*.test.ts` names `STUB_PHASES`, and `src/cli/stubs.ts` does not exist.
**Gate:** ORCH.

### T061: SC-002, readiness and recordings

**Files:** new `tests/unit/assembly-readiness.test.ts`.
**Needs:** G7. **Proves:** SC-002 with R3 and FR-002 under the lock; FR-004, FR-005, FR-063.

Every sentence of SC-002 and of plan §7.2's row:
- one missing, one stale and one non-fitting narration: `export` prints exactly `readiness`'s own `exportRefusals`, exits 1, changes 0
  files; `preview` exits 0 and prints the same lines after the path;
- one recording missing: `preview` exits 1 and names it; one MKV changed by a byte and another segment's WAV deleted: both commands
  exit 1 and name both segments, artifacts and states, 0 files changed;
- a removed segment that still has a recorded log: `export` exits 1, names the segment and the `krate-demo run` command, 0 files
  changed; `preview` exits 0 and prints the line;
- the injected `locate` replaces the snapshot between the first load and the lock, once recorded in the manifest, once only on disk:
  both commands exit 1, name `krate-demo validate`, 0 files changed besides the replaced ones.
**Gate:** ORCH.

### T062: SC-006, failures leave the old video

**Files:** new `tests/unit/assembly-failures.test.ts`.
**Needs:** G7. **Proves:** SC-006 with R5, SC-027's command half; FR-008, FR-012, FR-013, FR-028, FR-049, FR-055 (exit codes).

A project that already has a video. `it.each` over: a render that exits 1 (4), a failed check (4), an input changed during the render
(1), `stalled` (4), `stopped` by `SIGINT` through `io.signals` (5), a peak always over the limit (4, 4 encodes, 0 render calls), a
failed write of the track (`createNarrationImporter({ fs })`), of the SRT file and of the assembly (`deps.fs`), of a file in the work
folder, and of the final rename (each 4 and `write_failed` with the file's name). Each: the old video's hash unchanged, no
`render/.work`, no lock, no `*.tmp` file. The same table through `preview` where the row applies to it. A planted `render/.work` with a
file in it is gone after the next command. Version 2 log, version 2 capture record, no content range, no latency, through both
commands: exit 1, the segment's ID, both versions for the first two.
**Gate:** ORCH.

### T063: SC-003 and SC-014, same bytes and the only coupling

**Files:** new `tests/helpers/build-assembly-child.ts`, `tests/unit/{assembly-same-bytes,assembly-coupling}.test.ts`.
**Needs:** G7. **Proves:** SC-003, SC-014; FR-020, FR-022, FR-056, FR-057.

- `assembly-same-bytes.test.ts`: one project copied into two folders; `build-assembly-child.ts` runs `exportCommand` with the fake
  FFmpeg in two `process.execPath` children; `render/assembly.json` is byte-equal, and so is `media/subtitles.srt`. The text holds
  neither folder's path, no drive letter, no ISO date. One changed title, one changed setting and one changed recording give three
  further, pairwise different hashes. The child imports nothing that imports `vitest` (`narration-project.ts` does so, through
  `engine-run-context.ts`), so it only opens a project that the test has built and gets its environment from the parent.
- `assembly-coupling.test.ts`: the real importer's `fit` handed through `{ ...fixtureImporter(), fit, readiness, writeTrackTo }` gives a
  byte-equal preview assembly; `runtimeSpecifiers` over every file of `src/assembly/` finds no run-time import of `src/narration/`, and
  the only specifier into that folder at all is a type import of its `index.ts`; the scan refuses a planted run-time import.
**Gate:** ORCH.

### T064: SC-029 and SC-030, defaults and encoder

**Files:** new `tests/unit/assembly-defaults.test.ts`.
**Needs:** G7. **Proves:** SC-029, SC-030; FR-032, FR-052, FR-059, FR-068 to FR-070.

Through `exportCommand` without a configuration file: -14 LUFS, -1 dBTP, 12 dB, `drawSubtitles` true, two closing lines equal to the
snapshot's plugin name and vendor in that order, CRF 18, 256000. The recorded render call names `libx264` with `-crf 18`, the encode
call `aac` with `256000`; with `hevc` it is `libx265` with `-crf 18`; no call of the whole log names a hardware encoder. A configuration
with `crf`, and one with `audioBitRate`, is exit 2 with its pointer and 0 changed files.
**Gate:** ORCH.

---

## G9: Integration (sequential)

### T070: CI workflow and its gate mirror

**Files:** `.github/workflows/demo-ci.yml`; `tools/hooks/guard-ci-gates.js`.
**Needs:** G8. **Proves:** FR-060; SC-026's content (written, **not pushed**).

**Failing test first:** add the glob to the workflow only and run `node tools/lint-gate-mirrors-ci.js`: red, because the gate lacks it.
**Implementation:** in the step "contract tests" of job `orchestrator-windows`: `"contracts/assembly/*.test.mjs"` at the end of the
glob list, and `narration and assembly` in place of `and narration` in the error text and in the notice text. In the `demo-ci.yml`
entry of `NODE_SUITES` the same glob. No job, no other step, no FFmpeg on the runner. If Phase 12 changed the texts, extend them as
they are.
**Checks:** `node tools/lint-gate-mirrors-ci.js` and its `--self-test`; `node --check tools/hooks/guard-ci-gates.js`;
`npx --yes yaml@2.6.1 valid < .github/workflows/demo-ci.yml`; the three workflow-text lints.
**Gate:** TOOL.

### T071: `lanes.md` and PENDING-CI

**Files:** new `specs/krate-demo-phase15/evidence/lanes.md`.
**Needs:** T036, T070.

In the form of `specs/krate-demo-phase14/evidence/lanes.md`: header, order, shared rules, then one Field / Value table per lane with
SC, why it is a lane, what the user does first, the exact command, what it runs, the record file, when it passes, status.

| Lane | SC | What the user does first | Command | Record |
|---|---|---|---|---|
| T15 | SC-023 | Nothing. The main loop runs it alone on the machine | `node specs/krate-demo-phase15/evidence/lane-t15-speed.mjs` | `records/lane-t15/result.json` |
| A15 | SC-024 | Lanes U14 and C14 of Phase 14 are done; the voice files are still in their folder | `node specs/krate-demo-phase15/evidence/lane-a15.mjs` | `records/lane-a15/{result,assembly}.json`, logs |
| U15 | SC-025 | A15 has passed; the user watches both videos with sound and answers six questions to the main loop | `node specs/krate-demo-phase15/evidence/lane-u15.mjs` prints paths, hashes and questions | `records/lane-u15/record.json` |
| CI | SC-026 | Opens the roadmap's one pull request | `demo-ci.yml` | log lines in `compliance.md` |

**PENDING-CI:** SC-026, workflow `demo-ci.yml`, job `orchestrator-windows`, steps `vitest` and `contract tests` (its line names
`contracts/assembly`). It stays pending until the user opens that pull request.
Also say what is not needed, with the reason (spec, end of "Lanes that need the user or the main loop"): plugin bundle build,
pluginval, `tools/gen-screenshots.js`, clang-tidy, the CPU lane, an authoring trial; and that a red T15 is a look at the machine first,
then a defect or a ruling, never a moved bar.
**Check (own):** every script named exists and passes `node --check`; every command is a repository-relative line.
**Gate:** none (`specs/`).

### T072: Closing

**Files:** `src/assembly/errors.ts` (`notImplemented` removed); new `specs/krate-demo-phase15/evidence/records/closing.md`.
**Needs:** T070, T071. **Proves:** SC-015; the fence; no placeholder left.

1. `grep -rn "notImplemented\|not implemented yet" src/assembly src/cli contracts/assembly tests/unit` finds nothing of this phase; then
   the function goes.
2. From `apps/krate-demo`: `npm run typecheck`, `npm run lint`, `npm run check:no-ai`, `npm run check:plugin-names`. From the root:
   `node tools/lint-demo-no-ai.js --root specs/krate-demo-phase15/evidence`, `node tools/lint-serial-test-runs.js`,
   `node tools/lint-test-scope.js`, `node tools/lint-tidy-scope.js`, `node tools/lint-gate-mirrors-ci.js`. No C++ and no plugin changed, so
   `lint-odr` and the plugin lints are not reached. The gate runs vitest and the contract tests; this task does not repeat them.
3. **Fence.** `git status --porcelain=v1 --untracked-files=all` against rule 1. `git diff <phase base> -- apps/krate-demo/package.json`
   shows only the two script lines.
4. **`npm run test:assembly`** again only if a file of `src/assembly/`, `src/capture/wav.ts` or `tests/assembly-real/` changed after
   T040's last run. A green result on the same code is final.
5. Delete `F:/tmp/krate-demo-phase15/` except the last `test-assembly` log. Leave `F:/tmp/krate-demo-phase14/` alone.
6. `closing.md`: phase base, commands with their last lines, T040's measured values, the lanes deferred to the main loop with their
   commands, PENDING-CI.
**Gate:** ORCH and TOOL (closing group).

---

## Notes for the comply step

- The rows are judged by `spec.md` **after T002**, so with R1 to R6.
- SC-016 to SC-022 and the frames half of SC-028 are proved by `npm run test:assembly`, not by the gate. The compliance stage runs it
  once itself (spec, "Success Criteria") and cites its log lines.
- SC-023, SC-024 and SC-025 are **pending lanes**, SC-026 is **PENDING-CI**. None is a pass before its record or log line exists.
  A15 cannot pass before Phase 14's U14 and C14.
- SC-006's stall and stop have two proofs: the timer, the kill and the wait in `assembly-ffmpeg.test.ts` against the real
  `createRunTool`; the exit codes and the cleaning up in `assembly-failures.test.ts`. The second alone proves nothing about the timer.
- `audio.plugin[].samples` (correction 3) is not in plan §4.2's table. It follows from FR-019 and plan §3.8.
- FR to SC: plan §7.3, read with correction 5.
