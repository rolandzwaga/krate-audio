# Tasks: Krate Demo Phase 16, End-to-End Workflow and First-Prototype Acceptance

**Spec:** `specs/krate-demo-phase16/spec.md` (DS1 to DS9, FR-001 to FR-034, SC-001 to SC-023, Clarifications).
**Plan:** `specs/krate-demo-phase16/plan.md` (§0 corrections, §2.1 order inside the acceptance script, §3 module design 3.1 to
3.15, §4 data and record versions, §6 safety, §7 test plan, §8 build integration, §10 lanes, §11 risks, §12 PD1 to PD16, §12.1
R1 to R14).
**Roadmap:** `specs/Krate-demo-roadmap.md` Phase 16; Decisions log (S1 no AI inside, S2 voice is imported, S4 validation is the
only gate, Q9 no publishing).
**Date:** 2026-12-25. **Branch:** `feat/krate-demo`. HEAD at writing: `17e9a0e72`.
**Status:** DRAFT task list. Nothing implemented. **Platform:** Windows only (user ruling 2026-12-15).

**THE APPLICATION CONTAINS NO AI.** No task adds a model call, a speech service, an MCP server or a network call. The LLM of the
trial runs in the user's own tool. No agent plays its part, and no agent writes the acceptance file.

---

## How to read this file

- Groups run in order. A group marked **[P]** runs its tasks at the same time. Each of its tasks creates new files, or edits an
  existing file that is no barrel, index, configuration or workflow file and that no other task of the group touches. File
  lists are pairwise disjoint within a [P] group.
- Every shared-file edit of the phase is in **T003**: the root `.gitattributes` and the two committed data files. No other shared
  file changes: no `package.json`, `tsconfig.json`, lint configuration, `vitest.config.ts`, schema, `CMakeLists.txt` or workflow.
- Each task is the executor's binding instruction: files, the failing test to write first, the implementation, the gate.
  Where `plan.md` holds a signature block, a table, a text or a PD, the task names it and **that plan text binds the task as if
  copied here**, as amended by "Corrections to the plan" below. The same holds for every bullet of an SC the task proves. Only
  T002 changes the spec.
- **Canonical order: failing test → implement → zero warnings → tests pass.** A task writes its test first and runs it red, by a
  missing file or an assertion.
- Paths are relative to `apps/krate-demo/` unless they start with `specs/`, `tools/`, `plugins/` or `.github/`. `evidence/` is
  `specs/krate-demo-phase16/evidence/`.
- **No probe** in this phase. **No C++**, so no C++ test executable, no CMake change, no clang-tidy target and no ODR search. **No
  `editor.uidesc` change**, so no XSLT. **No demo-file schema change**, so no `FORMAT.md` or example change: a task that finds it
  would need one STOPS AND SURFACES.
- Never commit, never push, never trigger CI. The main loop commits; the user opens the roadmap-wide pull request.

### Preconditions the main loop meets before the build stage

1. No other build stage has uncommitted work under `apps/krate-demo/`, `tools/` or `.github/`. At writing there is none.
2. `apps/krate-demo/node_modules` exists.
3. Nothing else. The build stage needs no FFmpeg, no phase tree, no desktop and no user file. The lanes do (`lanes.md`, T050).

### Dispatch instructions (read before converting this file into groups)

- **`native_targets`:** EMPTY. **`test_targets`:** EMPTY. **`plugins_touched`:** EMPTY.
- **Parallel groups:** G2, G3 and G4 are `parallel=true`. G1, G5 and G6 are sequential.
- **Gate lanes per group** (`.claude/workflows/krate-demo-phase.js` picks them from the files): G1: none. G2, G3 and G4: ORCH.
  G5: none (`specs/` only). G6: ORCH, as the closing group. TOOL and the native lane are not reached: no file under
  `tools/` or `.github/` changes and no C++ does.
- **Files under `specs/` are reached by no gate lane.** So every task that writes an evidence script runs its own checks (rule 9)
  and quotes their last lines, and T051 runs all of them once more together.
- **Planned stops** (the task returns **blocked**, having written nothing further): T001 (an unexpected file in the tree); any
  task that needs a frozen shape changed (rule 7), a schema change, a path outside rule 1's fence, or a ruling that the
  spec does not hold.

### Rules every task obeys (a task that breaks one is defective)

1. **Scope fence.** Only these paths change in the build stage:
   - root `.gitattributes` (T003 only);
   - `src/cli/{help,preview,assembly-inputs}.ts`, `src/narration/readiness.ts`; any other file under `src/` only by the rule for
     a chain defect (T021, T030);
   - new `GUIDE.md`, `krate-demo.cmd`;
   - `tests/unit/{cli,assembly-readiness,assembly-inputs,engine-narration-seam,assembly-preview,narration-readiness}.test.ts`,
     `tests/unit/{engine-helpers,assembly-project-helper}.test.ts`; new
     `tests/unit/{workflow-chain,export-refusals,guide-doc,launcher}.test.ts`;
   - `tests/helpers/{scripted-capture,assembly-project}.ts`, new `tests/helpers/workflow-chain.ts`;
   - `specs/krate-demo-phase16/**`.

   **Never:** anything under `plugins/`, `dsp/`, root `tests/`, `extern/`, `cmake/`, `tools/`, `.github/`; `host/`, `contracts/`,
   `authoring/`, `patterns/`; `package.json`, any lockfile, `eslint.config.mjs`, `vitest.config.ts`, `tsconfig.json`; another
   phase's `specs/` folder; `specs/krate-demo/trials/`; `.claude/`; `macos.txt` (the user's file).
2. **Never the user's real setup.** No test loads a plugin, starts a real host, a recorder or FFmpeg, or writes to a system
   plug-in folder, `ProgramData` or the user's settings. Vitest projects live under `useTempDir`; `node --test` projects under a
   folder made with `fs.mkdtemp` in the OS temporary folder and removed after the case. `APPDATA`, `LOCALAPPDATA`,
   `ProgramData`, `TEMP` and `TMP` point into it for every command a test runs. Agent scratch goes to `F:/tmp/krate-demo-phase16/build/`.
   Nothing under `F:/tmp/krate-demo-phase14/` or `F:/tmp/krate-demo-phase15/` is written or deleted: the user's open lanes need it.
3. **Never a lane that needs the user or the main loop.** No agent runs `trial.mjs`, `v16-voice.mjs`, `acceptance.mjs`,
   `lane-u16.mjs` or `lane-b16-build.mjs` against the real data file, builds a plugin bundle, runs pluginval,
   `tools/gen-screenshots.js` or `tools/gen-site.js`, records the desktop, or reads, makes or asks for the user's voice files. The
   scripts are tested through their exported functions on planted data only.
4. **No AI, no network.** `dependencies` stays `{ "ajv": "8.20.0" }`. No `fetch`, `node:http(s)`, `node:net`, `node:tls`,
   `node:dgram` or `node:dns`. No new `child_process` user under `src/`.
5. **No plugin name in a script or in the guide.** Rule of `tools/lint-demo-plugin-names.js:31-37`: the folder names under
   `plugins/` except `shared`, in any letter case. Only `evidence/acceptance-profundum.json`, `evidence/projects/profundum/`, `lanes.md`,
   `acceptance.md` and records may name one. Tests that need two plugins use the made-up names `alpha` and `beta`.
6. **Zero warnings.** `npm run typecheck`, `npm run lint`. No suppression without a reason on the same line. No `.skip`, `.only`,
   `.todo`, `skipIf` or `runIf`. No media file is committed.
7. **Frozen shapes.** The exports in plan §3.2, §3.4, §3.5, §3.8, §3.9, §3.10 and §3.12, the shapes in "Frozen record shapes" below
   and the fixed texts of plan §3.9.1 are frozen. A task adds private helpers in its own files freely. A needed change is STOP
   AND SURFACE, never an edit of another task's file.
8. **A red that is another module's defect** is named in the notes and left red. In an ORCH file the group's gate fixer takes it. In
   an evidence script T051 takes it. Only a missing ruling is `blocked`. No assertion is loosened, no bar moved.
9. **One heavy job at a time; light commands only.** A [P] task runs only: `npx tsc --noEmit -p tsconfig.json`,
   `npx eslint <its files> --max-warnings 0`, `npx vitest run <its test files>`, and for an evidence script `node --check <file>`,
   `node --test <its .test.mjs>` and, from the repository root, `node tools/lint-demo-no-ai.js --root specs/krate-demo-phase16/evidence`.
   Never `npm ci` or the whole suite: the group's gate runs it. No tool call over 270 s.
10. **Version first.** Every reader of a JSON file of this phase parses it, reads `schemaVersion` alone, and refuses another or a
    missing value with both versions named, before it reads anything else (`readVersioned`).
11. **The user's folders stay secret.** The voice folder's path and the `--keep` folder's path are in no record, log, file or
    output line, in any spelling. Every line and record that could hold one goes through `redactor`.
12. **Byte-stable files.** New text files are UTF-8 without a byte order mark, LF, one final newline, `krate-demo.cmd` excepted (CRLF).
13. **An evidence script runs nothing on import.** It guards its command line with `import.meta.main`, exports `main(argv, seams?)`
    where the plan says so, and uses exit codes 0, 1 and 2 as plan §3.15 defines them.

### Lanes (referenced by every task)

- **Orchestrator lane (ORCH)**, from `apps/krate-demo`: `npm ci`, `npm run typecheck`, `npm run lint`, `npx vitest run`,
  `npm run test:contracts`, `npm run check:no-ai`, `npm run check:plugin-names`.
- **Evidence checks (EV)**, agent-run, in no gate: rule 9's three commands for the task's own script. SC-010 to SC-012 and SC-021 to
  SC-023 rest on them. T051 runs `node --test "specs/krate-demo-phase16/evidence/*.test.mjs"` whole.
- **Lanes no agent runs:** manual page, B16, T16, the data file's four members, V16, A16, U16, SC-017 and CI, registered in
  `evidence/lanes.md` by T050 only.

### Corrections to the plan made in this list (binding; no FR or SC gets weaker, every assertion of plan §7 is kept)

1. **`lane-common.mjs` comes before the guide.** `guide-doc.test.ts` needs `seedProblem` (plan §7.3), which plan §3.8 puts into
   `lane-common.mjs`. Plan §8.5 builds that file one step too late.
2. **The trial record also stores `run-configuration.json`**, the bytes `start` copied into the project, with its SHA-256 in
   `trial.json` (`runConfigurationSha256`). `checkRecord` needs no scratch folder and validates a stored round again. Without the
   file it could only use Phase 8's default run configuration, which is not the one the rounds were judged under.
3. **Two scripts are split, so that their parts can be built and tested at the same time.** The command files re-export the parts, so
   every export of the plan is still found where the plan has it:
   - `evidence/trial-record.mjs`: `settle`, `checkRecord`, `confirmationProblem`, `readTrial`; `evidence/trial.mjs`: the commands;
   - `evidence/acceptance-checks.mjs`: `PLANNED`, `collectFacts`, `projectState`, `evaluate`; `evidence/acceptance-frames.mjs`:
     `framePair`, `judgementMarkdown`, `parseJudgement`, `verdictOf`; `evidence/acceptance.mjs`: `main`.

   The cases of plan §7.1 are split the same way, one `*.test.mjs` per module, all found by the glob the spec names.
4. **`evidence/planted-trial.mjs`** (test code) builds a trial record round by round. Four test files need one.
5. **A chain script needs one entry per take.** `scriptedCapture` answers a call past the end of `attempts` with a default take whose
   WAV is a text stub. `openChain` therefore supplies more `writeWav` entries than any chain case can use, and a case counts
   its takes through `chain.starts.recorder`.
6. **`LOCALAPPDATA` in the chain is an empty folder of its own**, not `stubVst3Roots`' folder, which holds
   `Programs/Common/VST3` and would break SC-001's "empty". The three `CommonProgramFiles` variables still come from `stubVst3Roots`.
7. **No CI workflow change.** The step "vitest" finds the four new test files by its glob (`demo-ci.yml:89`), and the commit gate
   mirrors the workflow as before (plan §8.3). T051 states it with evidence, so that nobody looks for a missing edit.
8. **`compliance.md` is no task.** The workflow's report stage writes it.

### Frozen record shapes (every script and every planted record uses exactly these)

| File | Members |
|---|---|
| `records/lane-b16-<plugin>/result.json` | plan §3.13: `schemaVersion: 1, lane: 'b16', plugin, head, phaseBase, pass, binaries: { host, plugin: { path, bytes, sha256 } }, build, warnings` |
| `<trial>/trial.json` | plan §3.10: `schemaVersion: 1` first, Phase 8's members, `dataFile`, `manualUrl`, `runConfigurationSha256`, `finishedAt`, `confirmation: { demoSha256, at }` or absent |
| `<trial>/rounds/<n>/round.json` | Phase 8's members, `missing: number[]`, `feedback: boolean` |
| `records/lane-v16-<plugin>/record.json` | plan §3.11: `schemaVersion: 1, lane: 'v16', plugin, head, demoSha256, trialRecord, pass, files: [{ narrationId, text, name, bytes, sha256, durationMs, kept }]` |
| `records/lane-a16-<plugin>/result.json` | `schemaVersion: 1, lane: 'a16', plugin, head, demoSha256, verdict: 'failed' \| 'pending-judgement' \| 'passed', pass` (true only with `passed`), `checks: [{ id, pass, detail }], video: { file, bytes, sha256 }, frames: [{ parameterId, segmentId, before: { file, sha256, index, ms, value }, after: { ... } }], commands, trace: 'trace.json'` |
| `records/lane-u16-<plugin>/record.json` | `schemaVersion: 1, lane: 'u16', plugin, head, videoSha256, questions: string[6], answers: null \| ('yes' \| 'no')[6], pass` (true only with six times `yes`), `keptCopy: null \| { files, bytes, checkedAt }` |

`pass` in U16's record is written by the main loop together with the answers; `check-acceptance.mjs` works it out from `answers`
itself and reports a record whose `pass` disagrees.

### Expected reds, by gate

None. Any red after a group's gate is a real red.

---

## Dependency overview

```
G1 (seq)  T001 phase start > T002 R1 to R14 into spec.md > T003 .gitattributes, data file, run configuration
G2 [P]    T010 refusal lines   T011 help   T012 launcher   T013 helper options   T014 trial-rules.mjs   T015 lane-common.mjs
              |                    |                            |                    |                      |
G3 [P]    T020 export-refusals  T022 GUIDE.md (T014,T015)   T021 chain (T013)   T024 trial-record (T014,T015)
          T023 lane-b16 (T015)  T025 planted-project (T013)  T026 frames         T027 lane-u16 (T015)
              |
G4 [P]    T030 SC-003 to SC-005 (T021)   T031 trial.mjs (T024)   T032 v16-voice.mjs (T024)
          T033 acceptance-checks (T025)  T034 check-acceptance, acceptance.md (T024)
              |
G5 (seq)  T040 acceptance.mjs (T026, T032, T033)
G6 (seq)  T050 lanes.md, PENDING-CI > T051 closing
```

### SC to task

| SC | Proved by | Built in |
|---|---|---|
| 001, 002 | gate | T021 (T013) |
| 003, 004, 005 | gate | T030 |
| 006, 007 | gate | T020 (T010) |
| 008 | gate | T011 |
| 009 | gate | T022 (T014, T015) |
| 010 | EV | T014, T024, T031 |
| 011 | EV | T015, T026, T033, T040 (T025) |
| 012 | EV | T034 |
| 013 | lane T16 | T031 |
| 014, 015, 018 | lane A16 | T040 |
| 016 | lane U16 | T027 |
| 017 | main loop, after U16 | T034 |
| 019 | **PENDING-CI** | T050 names the job |
| 020 | gate | T012 |
| 021 | EV | T024, T031, T032 |
| 022 | EV | T032, T040 |
| 023 | EV | T027 |

FR to SC: plan §7.5.

---

## G1: Phase start (sequential)

### T001: Tree, phase base, tools, name check

**Files:** new `specs/krate-demo-phase16/evidence/records/start.md`.
**Proves:** the phase base that `phaseBase()`, `gate.no_ai` and the comply step read.

No test (a record, not code). From the repository root:
1. **Tree.** `git status --porcelain=v1 --untracked-files=all` prints only lines under `specs/krate-demo-phase16/`,
   `specs/krate-demo-phase13/`, `specs/krate-demo-phase14/evidence/records/lane-b14/` and `macos.txt`. Anything else, above all a
   changed file under `apps/krate-demo/`, `tools/` or `.github/`: STOP AND SURFACE.
2. **Phase base and tools.** `git rev-parse HEAD`; `node --version` (24.12 or later within 24);
   `node -p "require('./apps/krate-demo/node_modules/ajv/package.json').version"` prints `8.20.0`; `where pwsh`. FFmpeg is recorded if
   found and is not needed by any task.
3. **Name check.** `grep -rnwE "runSegmentCommand|notRecordedLine|openChain|ChainOptions|CommandEnd|Chain" src tests` in
   `apps/krate-demo` finds no declaration. A hit is recorded; one in a file of rule 1's list is STOP AND SURFACE.

Write `start.md` with `## Phase base: <40-hex sha>`, `## Starting status`, `## Tools`, `## Name check`, `## Date`.
**Gate:** none.

### T002: The plan's refinements R1 to R14 into the spec

**Files:** `specs/krate-demo-phase16/spec.md`.
**Needs:** T001. **Proves:** that the requirement rows, not only the plan, hold what later tasks build.

No test (a document). Write the texts of plan §12.1 **word for word** into the rows each refinement names: R1, R2 and R3 into FR-014
point 3 (R1 removes "until 500 ms after its end"); R4 and R5 into FR-018, DS1, "Existing repo pieces", SC-006's list and "New
components"; R6 into SC-010; R7 into FR-012; R8 into FR-018, FR-019, FR-034, SC-011, SC-014, SC-016, SC-022, SC-023, the lanes
table and "New components"; R9 into SC-015 and SC-011; R10 into FR-018, FR-020, FR-011, SC-009's row "Configuration files" and SC-011;
R11 into FR-015, SC-013 and SC-021; R12 into FR-027 and SC-012; R13 into the Contracts table, FR-015 and SC-010; R14 into SC-011. Where the plan
says a row "gets the case", write the case in the row's own style. Mark each added or changed sentence with `[R1]` to `[R14]` and add one
line per refinement under `## Review notes`.
"New components" also gets the files of corrections 3 and 4 (`trial-record.mjs`, `acceptance-checks.mjs`, `acceptance-frames.mjs`,
`planted-trial.mjs`), marked `[tasks]`. Change nothing else.
**Check:** `git diff --no-index` or the notes quote every changed row; `grep -c "\[R<n>\]"` finds at least one hit for each n from 1 to
14; no threshold in the file is lower than before.
**Gate:** none.

### T003: Shared files and committed data

**Files:** root `.gitattributes`; new `evidence/acceptance-profundum.json`; new `evidence/projects/profundum/run-configuration.json`.
**Needs:** T002. **Proves:** plan §8.1 and §4.1; the files that T015, T022 and T050 rely on.

No test of its own: T015's and T022's cases read both files, T012 the line ends.
1. `.gitattributes`: append two entries, each with a comment line that says why:
   `apps/krate-demo/krate-demo.cmd text eol=crlf` (a batch file, whatever `core.autocrlf` says) and
   `specs/krate-demo-phase16/evidence/projects/** -text` (the manual and the run configuration are hashed byte for byte).
2. `acceptance-profundum.json`: plan §4.1's object exactly, with `demoFile`, `trialRecord`, `segmentEdit` and `narrationEdit` `null`.
3. `run-configuration.json`: a byte copy of `apps/krate-demo/tests/fixtures/demo-files/profundum-reference/run-configuration.json`, which
   holds the update-state seed.

The data file names `manual.html`, which does not exist yet. The main loop makes and commits it (lane "Manual page"), no task.
**Check:** `git check-attr eol text -- apps/krate-demo/krate-demo.cmd specs/krate-demo-phase16/evidence/projects/profundum/run-configuration.json`
prints `crlf` for the first and `text: unset` for the second; both hashes of step 3 are equal and quoted; the JSON parses.
**Gate:** none.

---

## G2: Independent parts [P]

### T010: Refusal lines that name the repair command

**Files:** `src/narration/readiness.ts`, `src/cli/assembly-inputs.ts`, `src/cli/preview.ts`,
`tests/unit/{assembly-readiness,assembly-inputs,engine-narration-seam,assembly-preview,narration-readiness}.test.ts`.
**Needs:** G1. **Proves:** FR-007 points 4 and 5; the red half of SC-006.

**Failing test first** (plan §7.6; change the pinned texts, see them fail, then implement):
- `assembly-readiness.test.ts:69-71`: the line for the missing voice is exactly plan §3.2's table row `missing`, for the stale voice row
  `stale` with `--confirm-text <nid>`; `:92`: both recording lines end with `; run krate-demo run "<dir>" --host <exe> --segment <id>`.
- `assembly-inputs.test.ts:456-467` (eleven patterns) and `:479-481` (two lines): the same ending. The patterns stay anchored with `$`.
- `engine-narration-seam.test.ts:167`: `segment second: voice file second_voice is missing; run krate-demo import-voice "<dir>" --from <dir>`.
- `assembly-preview.test.ts:282`: `segment two: it has no current recording; run krate-demo run "<dir>" --host <exe> --segment two\n`.
- `narration-readiness.test.ts:43-47`: one more assertion per line, that it contains its command.
- New cases in `narration-readiness.test.ts`: each of the six rows of plan §3.2's table gives exactly that line, `does_not_fit`
  unchanged and without a command; and `runSegmentCommand('C:\\a b', 'x')` is `krate-demo run "C:\a b" --host <exe> --segment x`.

**Implementation:** plan §3.2 and §3.3. `runSegmentCommand` and `notRecordedLine` are exported by `readiness.ts`; `src/cli/` imports them,
never the other way round (PD2). Several problems of one segment stay on one line with one command (PD3). `removedSegmentLines` prints
the same bytes as before. The type `Readiness`, the exit codes and `underLock` do not change. If another existing test pins one of these
lines, change its text in the same way and name it in the notes; a file outside rule 1's list is STOP AND SURFACE.
**Gate:** ORCH.

### T011: Help text with the steps

**Files:** `src/cli/help.ts`, `tests/unit/cli.test.ts`.
**Needs:** G1. **Proves:** SC-008, FR-006.

**Failing test first**, in the help case of `cli.test.ts`: a table `init 1, metadata 1, export-pack 1, validate "5 and 6", run 7 and 10,
narration-script 8, import-voice 8 and 10, preview 9, export 10`: the one help line that starts with the subcommand contains the word
`step` or `steps` and the numbers; `presentation` and `status` have no step number; the text contains `GUIDE.md` and `krate-demo.cmd`; the
exact `preview` and `export` lines at `:97-98` get their step; the existing assertions on the outside steps (`steps 2 to 5`, `calls no
model`) stay and pass.
**Implementation:** plan §3.1's texts, every entry on one line in the code; the paragraph "Outside the application" word for word as it is.
**Gate:** ORCH.

### T012: The launcher

**Files:** new `krate-demo.cmd`, new `tests/unit/launcher.test.ts`.
**Needs:** T003 (line ends). **Proves:** SC-020, FR-032.

**Failing test first** (plan §7.4): start with `spawnSync('cmd.exe', ['/d', '/s', '/c', '""<cmd path>" <args>"'],
{ windowsVerbatimArguments: true, cwd, env, encoding: 'utf8', timeout: 20_000 })`, as `metadata-bundle-hash.test.ts:39-40` does, with the
folder of `process.execPath` first on `PATH` in the passed environment (never in `process.env`). The working folder is a temporary one with
a space in its name. Each case compares exit code, stdout and stderr with `runCliChild` of the same arguments and folder:
1. "--help": exit 0;
2. "a relative project path with a space": `status "my project"` on an empty project made with `createProject` in that folder: exit 0,
   the output names that project, so the argument arrived as one and the caller's folder was used;
3. "a failing command": `status` of a folder that is no project: exit code not 0 and equal;
4. "a usage error": an unknown option: exit 2;
5. "no bin entry": `package.json` has no member `bin`;
6. "CRLF": every line of `krate-demo.cmd` ends with CRLF.

**Implementation:** the three lines of plan §3.7, written with CRLF. The checkout attribute alone does not convert a file you write.
**Gate:** ORCH.

### T013: Two additive options in the test helpers

**Files:** `tests/helpers/scripted-capture.ts`, `tests/helpers/assembly-project.ts`, `tests/unit/engine-helpers.test.ts`,
`tests/unit/assembly-project-helper.test.ts`.
**Needs:** G1. **Proves:** what T021 and T025 stand on (PD4).

**Failing test first:**
- `engine-helpers.test.ts`, "scriptedCapture writes a real WAV when asked": an `AttemptScript` with `writeWav` is called once with the file
  and `{ sampleRate, contentStartSample, contentEndSample }` of the take; the file on disk is what it wrote; the capture record's bytes and
  SHA-256 of the audio file are those of that file. Beside it: an entry without `writeWav` writes the stub bytes as before.
- `assembly-project-helper.test.ts`, "buildAssemblyProject takes a snapshot": with the snapshot of
  `tests/fixtures/demo-files/fixture-reference/plugin-metadata.json`, `metadata/plugin-metadata.json` of the project has its elements and
  `status` shows every recorded artifact `current`; without the option the project's snapshot is as before.

**Implementation:** plan §3.4. Both options are optional and default to today's behaviour; no existing call changes.
**Own check:** `npx vitest run` on the two files plus `assembly-export.test.ts` and `engine-narration.test.ts`.
**Gate:** ORCH.

### T014: `trial-rules.mjs`, the rules of the trial

**Files:** new `evidence/trial-rules.mjs`, `evidence/trial-rules.test.mjs`.
**Needs:** T002. **Proves:** the rule half of SC-010 (FR-012, FR-013, FR-014); the constants SC-009 compares with.

**Failing test first**, `trial-rules.test.mjs`, on the fixture plugin's snapshot (`fixture-reference/plugin-metadata.json`, changed in memory
where a case needs a stepped, a not automatable or a second linked parameter):
- "the request": `requestText({ manualUrl, manualSha256 })` holds "a clearly visible change", both values and no placeholder;
  `requestProblems16` is `[]` for it with LF and with CRLF, reports a changed fixed line, a missing line, another manual hash, and a filled-in
  field that names a catalog entry.
- "one table for the texts": for every condition of plan §3.9.2 a pair of words; each occurs in `REQUEST_LINES` and in `ITEMS[3]`.
- "sizes": continuous 0.50 to 0.59 is missing, 0.50 to 0.60 and 0.60 to 0.50 are not; a stepped parameter moved by one step is not
  missing, a change inside the same step is.
- "point 3, one case each, reported as missing": the control's page is never shown; the page left less than 600 ms after the change, and
  exactly 500 ms after it; the value does not change; one parameter right but not two; a change at time 0; at 99 ms; a popup open;
  a second `set_parameter` of the same parameter 200 ms later; a `load_preset` 200 ms later; a set of a not automatable parameter 200 ms
  later; a change after a `load_preset` with no set in between; an entry preset with no set in between. Beside them, **not** missing: a change
  at 100 ms, one whose page stays 600 ms, a change after a preset and a set, a not automatable parameter's own set.
- "points 1, 2, 4, 5, 6": each missing alone gives exactly that number; a wrong manual hash and an empty model give `[6]`; a complete file
  gives `[]`; several come in ascending order.
- "the sentence": `incompleteSentence([3, 5])` is, on one line,
  `The file is valid, but the request asks for more. Missing: <ITEMS[3]>; <ITEMS[5]>. Return the whole corrected file.`
- "the count": SC-010's five sequences, with `barRound`, `pasteBacks`, `polishRounds`, `lastComplete` and `meetsBar` compared exactly. Among
  them: valid in 3 and complete in 5 passes with 4 paste-backs and no polish round among 4 and 5.
- "no plugin name" with its positive control (rule 5).

**Implementation:** plan §3.9 to §3.9.3. Pure: no file access, no process; the application's functions come in through `app`. `countTrial`
and `requestProblems` are imported from `specs/krate-demo-phase8/evidence/lane-common.mjs`. Texts exactly as plan §3.9.1.
**Gate:** none; EV.

### T015: `lane-common.mjs`

**Files:** new `evidence/lane-common.mjs`, `evidence/lane-common.test.mjs`.
**Needs:** T001, T003. **Proves:** the shared half of SC-011 (R10, R13, R14), FR-018, FR-019's redaction.

**Failing test first**, `lane-common.test.mjs` (starts `node` and `pwsh` only):
- "readVersioned": version 1 is returned; version 2 and a file without a version throw, naming the file, the found value and `1`; text that is
  no JSON throws with the file's name.
- "readAcceptanceData": the committed data file is accepted with `needsTrial: false` and refused with `needsTrial: true`, naming the four
  null members; refused: an unknown member, a missing member, an absolute path, a path with `..`, back slashes, a `plugin` with a capital
  letter, a `runConfiguration` with another file name, `segmentEdit.member` other than `value` or `to`, a value outside 0 to 1.
- "seedProblem": null for the committed run configuration; a reason for no `seeds`, an empty list, and seeds without `sessionStartKeys`.
- "buildProblems": with a planted record and binaries, `[]`; one problem each for a failed record, a changed binary, a missing one, and a
  `gitDiffQuiet` seam that says the paths changed or the commit is unknown.
- "redactor": back slashes, forward slashes, JSON escapes and mixed case are all replaced; a value without the folder comes back unchanged;
  records are replaced at every depth.
- "runApp": `--version` with a `clean` that replaces one word: the log on disk holds only the replaced text.
- "runChild": a `node -e` child that starts a waiting grandchild and exceeds a small `guardMs`: `timedOut` is true and neither process is left;
  a child that reads stdin sees its end at once; `TEMP` and `TMP` are the scratch folder's.
- "hostProcesses": `hostProcesses('node.exe')` lists a child the test started as `pid@created` and no longer after its end; a shell that does not
  exist makes it throw.
- "paths": `laneRecords('alpha', 'v16')` is `specs/krate-demo-phase16/evidence/records/lane-v16-alpha`; `laneScratch('alpha', 'a16')` is
  `F:/tmp/krate-demo-phase16/alpha/lane-a16`.
- "no plugin name" with its positive control, over every `*.mjs` in `evidence/` that is there. T051 runs it over the finished set.

**Implementation:** plan §3.8 and §4.1. Only the listed names are imported from Phase 14's and Phase 15's `lane-common.mjs`. `phaseBase()`
reads this phase's `records/start.md`. `laneRecords` takes its root as an argument so that tests stay in a temporary folder. The guard
limits are hang guards, no timing bars.
**Gate:** none; EV.

---

## G3: Everything that needs one part of G2 [P]

### T020: Every refusal of `export`

**Files:** new `tests/unit/export-refusals.test.ts`.
**Needs:** T010. **Proves:** SC-006, SC-007 (FR-007, FR-008).

**Failing test first:** the file is the test. `it.each(ROWS)('export refuses: $name')` with the 44 states of plan §7.2, each row
`{ name, break, artifact, problem, repair, segment? }`, on one valid project of `buildAssemblyProject` per row. Every row asserts: exit 1; stderr
contains `artifact`, `problem` and `repair`, and `segment <id>` for points 4 to 6; `fake.callsOf('render')` is empty; the project's listing is
unchanged, by the full `listTree` for a refusal before the lock and by path, kind and SHA-256 after it (taking and removing the lock changes
its folder's date). `does_not_fit` is the only row without a command: its message says to shorten the text or to lengthen the demonstration.
A state that an existing case holds **with all these bars** is a row object with `heldBy: '<file>:<line>'` and no run, and one case checks that at
least 30 rows are in the table, that all 44 names of plan §7.2 are there, and that every `heldBy` file exists.
Beside the table: "preview says the same for a segment without a recording" compares `preview`'s line with `readiness`'s (`exportRefusals`).

"no approval, no publishing" (SC-007), three cases: every property name of `contracts/project/project.schema.json`, found recursively, and
every subcommand and option in `src/cli/usage.ts` is free of `approv` and `publish` in any letter case, with a planted name as the positive control;
`openProject` refuses a manifest with an added member `approval`.
**Implementation:** none in `src/`. A row that fails because a message lacks one of its three parts is a defect in FR-007: name the state in
the notes (rule 8). A row that needs more than 30 s is split, never given a longer limit.
**Gate:** ORCH.

### T021: The chain helper, SC-001 and SC-002

**Files:** new `tests/helpers/workflow-chain.ts`, `tests/unit/workflow-chain.test.ts`.
**Needs:** T013. **Proves:** SC-001, SC-002 (FR-001, FR-002, DS4).

**Failing test first**, `workflow-chain.test.ts`; the finished project is built once in `beforeAll` and copied per case (PD5):
- "init to export": `init`, `metadata`, `export-pack`, `validate`, `narration-script`, `import-voice`, `run`, `preview`, `export`, `status`: every
  exit code 0; the kinds in `status` are the twelve of `src/project/kinds.ts:5-8` and every line is `current`; `APPDATA`, `LOCALAPPDATA`
  and `ProgramData` folders are empty; `listTree` of `apps/krate-demo` without `node_modules` (path, size, modification time) is the same as before.
- "run before import-voice": the same demo, exit codes 0, every line `current`.
- "the outline and the report": the demo has a title, a purpose, a duration, a review item and a finding of severity warning; stdout
  of `validate` contains each value read from the demo object, and equals `renderReportText(report)` of the written report exactly.
- "an invalid file": each finding shows path, value, allowed values and fix.
- "more than 200 findings": 200 finding blocks and the number left out.

**Implementation:** plan §3.5, the interfaces exactly, with corrections 5 and 6. Seams as listed there; model for `metadata`:
`metadata-presentation.test.ts`, for `run`: `run-cli-run.test.ts`. Only `run` goes through `driveEngine`. The five variables are set in `env` and
in `process.env`, and put back after each case. `starts` counts every start of a fake host, recorder and FFmpeg process. `replayHashes()`
takes each hash from the manifest and checks it against the file on disk; a difference throws. The demo uses the fixture plugin of
`metadata-fixtures.ts` with two segments that hold what plan §3.5 lists.
**A red case is a defect of the application (DS1).** If its cause lies in one file under `src/` that no task of this group touches, write a
small failing case for it in this test file, fix it there and name both in the notes. Otherwise rule 8.
**While G3 runs**, other tasks write files under `apps/krate-demo`, so the listing of "init to export" may name one of them. That is no defect; the
group's gate decides.
**Gate:** ORCH.

### T022: The user guide

**Files:** new `GUIDE.md`, `tests/unit/guide-doc.test.ts`.
**Needs:** T011, T012 (the names it explains), T014, T015. **Proves:** SC-009 (FR-009, FR-010, FR-011, FR-031, FR-032 last sentence).

**Failing test first**, `guide-doc.test.ts` (plan §7.3), reading the guide with CRLF turned into LF, importing `trial-rules.mjs` and
`lane-common.mjs` with `pathToFileURL` as `lane-projects-phase12.test.ts:62` does:
- "ten steps in order", each heading `### Step <n>: <plan's words>`, with `**Who:**`, `**Command:**`, `**What you see:**`,
  `**If it is refused:**` and text after each; `none` only after `**Command:**`;
- "every command parses": each `krate-demo ` line in a code block through `parseCommand`, placeholders replaced by a word; `init`,
  `export-pack`, `validate`, `run`, `narration-script`, `import-voice`, `preview`, `export` and `metadata` all occur;
- "the fixed texts": the request block equals `REQUEST_LINES`, the sentence block `PASTE_SENTENCE`;
- "both example configurations": written to a temporary folder, accepted by `readRunConfiguration` and `readRenderConfiguration`;
  `seedProblem` finds nothing in the first;
- `it.each` over the sixteen rows of SC-009's table **after T002** (so with `seeds` and "network" in "Configuration files");
- "no plugin name" with its positive control.

**Implementation:** plan §3.6: order, headings, labels, placeholders `<plugin>`, `<bundle.vst3>`, `<build tree>`, `<projectDir>`. It is written
for a first-time user who needs no other document. "Stop a run" recommends `abort` and says that `Ctrl+C` through the launcher has not been
tried. The words `tools/lint-demo-no-ai.js` looks for in every file (rule `mcp-server`) do not occur. Every sentence about a command is checked
against its source and against the message it prints; none is written from memory.
**Own check:** rule 9, and `npm run check:no-ai`.
**Gate:** ORCH.

### T023: Lane B16's script

**Files:** new `evidence/lane-b16-build.mjs`, `evidence/lane-b16-build.test.mjs`.
**Needs:** T015. **Proves:** lane B16 can be run by the main loop (spec "Order"; PD8, PD13).

**Failing test first**, on seams for the build and the git calls, nothing built:
- "the target" is the bundle's file name without `.vst3`; the data file of another plugin gives another target;
- "installs on": a planted `CMakeCache.txt` with one of the two install switches ON gives exit 2, no build call and an unchanged listing;
- "busy" gives exit 2; no argument and a data file of version 2 give exit 2 with both versions named;
- "a passed build" writes the frozen shape with the hash of both planted binaries and exits 0; a warning or a failed build writes `pass: false` and
  exits 1; a missing binary does too;
- "no plugin name" with its positive control.

**Implementation:** plan §3.13, `main(argv, seams?)`. `cappedBuild(PHASE_TREE, [<target>, 'krate_demo_host'], log)` and `warningCheck` from
`specs/krate-demo-phase11/evidence/lane-b11-build.mjs`. Return done with notes "deferred to the main loop at close: run
`node specs/krate-demo-phase16/evidence/lane-b16-build.mjs specs/krate-demo-phase16/evidence/acceptance-profundum.json`".
**Gate:** none; EV. The real build is never run here.

### T024: The trial record and its check

**Files:** new `evidence/trial-record.mjs`, `evidence/planted-trial.mjs`, `evidence/trial-record.test.mjs`.
**Needs:** T014, T015. **Proves:** the record half of SC-010 and SC-021 (FR-013, FR-014, FR-015, FR-029; R11, R13).

**Failing test first.** `planted-trial.mjs` (test code) exports `plantTrial(root, { rounds, confirmation, ... })`: it builds a trial folder with the
layout of plan §3.10 from planted replies on the fixture plugin (`buildFixtureProject`, as `lane-t8-trial.mjs:812` does), each round's report made by
the application's own validator. `trial-record.test.mjs`:
- "a full record" gives `[]`, also when no scratch folder exists;
- "the bar": SC-010's count sequences as whole records;
- "messages": the fixed sentence is accepted for a valid incomplete round and refused with another item in it; a feedback marker at or after the
  bar round accepts free text; free text without the marker, and a marker before the bar round, are refused;
- "an edited reply" and "a demo.json that is not the reply's block" are found;
- "required fields", one case each: empty model, empty pack supply, a manual supply other than `whole`, a lesson without a resolution;
- "confirmation": none, and one for another `demo.json`, are problems, and `confirmationProblem` says the same;
- "versions": a `trial.json` without `schemaVersion` and with 2 is refused by `settle`, `checkRecord` and `confirmationProblem`, both versions named;
- "settle": run twice gives the same bytes; a round whose `polish`, `missing` or `message.txt` was left by an interrupted command is put right; it
  keeps a feedback message byte for byte;
- "the run configuration" of the record is used: a changed `run-configuration.json` is found by its hash (correction 2);
- "no plugin name" with its positive control.

**Implementation:** plan §3.10 (`settle`, `checkRecord`, `confirmationProblem`) and its bullets on `--check`, plus
`readTrial(recordDir)`. From Phase 8 only the exported functions are used; the private ones of `lane-t8-trial.mjs` are not copied blindly:
this module has its own reader for its own version. `checkRecord` covers everything of `lane-t8-trial.mjs:505-560` that is not tied to
Phase 8's lanes, and starts nothing.
**Gate:** none; EV.

### T025: The planted finished project

**Files:** new `evidence/planted-project.mjs`, `evidence/planted-project.test.mjs`.
**Needs:** T013. **Proves:** the ground T033 and T040 stand on (R14; plan §7.7).

**Failing test first**, `planted-project.test.mjs`:
- "the planted project is real": `readRunRecord` reads its run record; `openProject` with `status` shows the twelve kinds, all `current`;
  the importer's `readiness` has no refusal; the application's reader accepts every segment's execution log and capture record;
- "it holds what the checks read": in every log accepted `uploads`, `after.confirmed`, `actions[].midi`, the host's hash, the `audio` check whose
  message ends `, audible where expected`; one session with the seed and two equal hashes; `run-configuration.json` with a seed; the
  narration script written by the application's function; `trace` gives the manual hash and the model;
- "a break stays one break": `breakProject(copy, edit)` changes one member of one file, records the file again, and the listing by hash differs
  only in that file and the manifest.

**Implementation:** plan §7.7: `plantProject(root)` on `buildAssemblyProject(root, { snapshot, segments })` with a control for the second
parameter added to the snapshot, MIDI in both segments, two changed parameters, `demoType`, `provenance`; `copyProject`; `breakProject`. It runs in
plain Node, no Vitest hook. Nothing here is imported by a lane script.
**Gate:** none; EV.

### T026: Frame pairs and the judgement

**Files:** new `evidence/acceptance-frames.mjs`, `evidence/acceptance-frames.test.mjs`.
**Needs:** T002. **Proves:** the `framePair` and verdict cases of SC-011 (SC-015's rule, R9; FR-017).

**Failing test first**, on planted logs and timestamp lists:
- "even frames at 60 per second": the frame before is the last one before the change minus one frame period, the frame after the first one at
  or after 500 ms after the end; both indices and times compared exactly;
- "a frame stamped just before the change" is not taken, the one before it is; "timestamps that do not start at 0"; "a gap elsewhere moves
  nothing"; "a pre-roll offset" is added to the sample time;
- "a problem, never a guess": no frame before; a frame before more than 100 ms ahead of the change; a frame after more than 600 ms behind the end;
  a list that ends too early;
- "judgement": `parseJudgement(judgementMarkdown(pairs))` has every answer open; `yes` and `no` are read; `YES!`, `maybe` and an empty line
  are open; an unknown or missing section is an error;
- "verdict": all checks passed and no answers: `pending-judgement`; every answer yes: `passed`; one no, one missing answer, one failed check: not
  passed, with `failed` for the last.
- "no plugin name" with its positive control.

**Implementation:** plan §3.12, "The frame pair" and "`judgement.md`". Pure functions, no file access. Model:
`specs/krate-demo-phase12/evidence/lane-c12.mjs:395-445`.
**Gate:** none; EV.

### T027: Lane U16's script

**Files:** new `evidence/lane-u16.mjs`, `evidence/lane-u16.test.mjs`.
**Needs:** T015. **Proves:** SC-023 (FR-025, FR-034), and what SC-016's lane needs.

**Failing test first**, on a planted A16 record and a planted small project folder:
- "the questions": prints the video's path and the six questions of SC-016 word for word; writes the frozen shape with `answers: null`,
  `pass: false`, `keptCopy: null`;
- "refused", exit 2 and nothing written: no A16 record, one that has not passed, a video whose hash differs, a record of version 2, and a U16 record
  that already has answers for the same video;
- "keep": an empty folder gets every file, path, size and SHA-256 match, exit 0, `keptCopy: { files, bytes, checkedAt }`, the answers unchanged;
- "refused folders", exit 2 and nothing copied: one inside the repository, one inside `F:/tmp`, one not empty, and a junction that leads into
  either;
- "a copy changed before the check" (seam between copy and check): exit 1 and `keptCopy` stays `null`;
- "the folder's path" is in no output line and in no file, in any spelling;
- "no plugin name" with its positive control.

The temporary folders of this test lie in the OS temporary folder; the cases for the repository and `F:/tmp` pass a root through a seam, so that no
case writes there.
**Implementation:** plan §3.13. Notes: "deferred to the main loop at close: run `lane-u16.mjs <data file>`, then with `--keep <folder>`".
**Gate:** none; EV.

---

## G4: Everything that needs G3 [P]

### T030: Regeneration and the planted error in the chain

**Files:** `tests/unit/workflow-chain.test.ts` (created in T021; no other task of this group touches it).
**Needs:** T021, T010. **Proves:** SC-003, SC-004, SC-005 (FR-003, FR-004, FR-005).

**Failing test first**, each on its own copy of the finished project:
- "a longer voice": `import-voice` and `export` exit 0; `chain.starts.host` and `.recorder` unchanged; `replayHashes()` equal; the video's hash is new;
- "a changed text": after `validate`, `import-voice --confirm-text <id>` and `export`: exit 0; the same zeros and equal hashes; the subtitle file
  holds the new text;
- "needs_rerecording": `export` exits 1, its line contains `krate-demo run` and `--segment <id>`; the listing is unchanged; zero starts;
- "does_not_fit": `export` exits 1, says to shorten the text or to lengthen the demonstration; the listing is unchanged; zero starts;
- "one segment": one action value of one segment changed and `validate` run: `status` has exactly 3 stale replay lines, all with that
  segment's key; `export` exits 1; `run --segment <id>` starts exactly one recording; `export` exits 0; all other replay hashes equal;
- "a planted error before the first run" and "and after the export": an unknown parameter ID; `validate`, `run` and `export` each exit 1 and
  name the ID or `krate-demo validate`; zero host, recorder and FFmpeg starts; `export` changes no file; with the original bytes and
  `validate`, `run` and `export` exit 0.

**Implementation:** cases only. A case that needs a voice length works it out from the recorded hold points, not from a constant copied out of a run. A red
is a defect of the application: T021's rule holds here too.
**Gate:** ORCH.

### T031: `trial.mjs`, the commands of lane T16

**Files:** new `evidence/trial.mjs`, `evidence/trial.test.mjs`.
**Needs:** T024. **Proves:** the command half of SC-010 and SC-021 (FR-012, FR-013, FR-015, FR-018, FR-028, FR-029, FR-033).

**Failing test first**, `trial.test.mjs`, with `seams.trialsDir`, `seams.scratch` and `seams.makeProject` (the planted project of
`buildFixtureProject`; `runRound` starts the real `validate` there):
- "start": the manual the data file names is copied byte for byte and its hash recorded; `request.md` keeps to the template; `run-configuration.json`
  is in the project **before** `metadata` runs; the record folder is `<date>-<plugin>-phase16-1`, then `-2`;
- "a second data file" with other values is followed by the same script;
- "start refused", exit 2 and an unchanged listing: an existing record folder, a missing manual, no usable B16 record, a run configuration the
  application refuses, one without a usable seed, a busy machine, a data file of version 2. A failure after `mkdir` removes the new folder;
- "round": an invalid reply, then a valid incomplete one (its `message.txt` is the fixed sentence, `polish` false), then a complete one; a reply
  without exactly one `json` block exits 2 with the format reminder; the next steps printed are this script's, not `runRound`'s;
- "the project is gone": it is made again with the run configuration before `metadata`; with another bundle hash exit 2;
- "feedback": after a complete round at or after the bar the file's bytes are `message.txt`, the next round is polish, the paste-backs to the bar do
  not change and `--check` accepts the record; before the bar, after an incomplete or invalid round, or an empty file: exit 2 and nothing changes;
  after `finish` it removes `finishedAt` and `confirmation`;
- "finish" refuses an incomplete last round; prints paste-backs, `demoType` and `targetDurationMs` next to the request's fields;
- "confirm" prints every segment's title, purpose and duration and every narration text of the last round and stores its hash and time;
- "--check": exit 0 only after `confirm`; it prints the number of paste-backs;
- "two candidates of one date" without `--trial`: exit 2 and the option's name; "no plugin name" with its positive control.

**Implementation:** plan §3.10; re-exports T024's functions. `runRound` and `supplyManual` come from Phase 8. No command asks anything through stdin.
No trial folder that existed before `start` is ever written. Notes: "deferred to the main loop at close: lane T16".
**Gate:** none; EV.

### T032: `v16-voice.mjs`, lane V16

**Files:** new `evidence/v16-voice.mjs`, `evidence/v16-voice.test.mjs`.
**Needs:** T024. **Proves:** SC-022, the V16 case of SC-021 (FR-019, FR-029, FR-030).

**Failing test first**, on planted trial records and planted voice folders; `import-voice` and `narration-script` through a seam:
- "no confirmation", "one for another demo.json", "the data file names another demo file": `prepare` and `check` exit 2, nothing written;
- "prepare": every entry on the first run; with an earlier record and one changed text exactly that entry, and the names of the kept files;
- "check": one accepted file per entry gives the frozen shape, `pass: true`, exit 0; a missing file, two files for one entry, an unknown
  extension and an unchanged entry with another hash are refused, each named by its file name only;
- "refused folders", exit 2: missing, inside the repository, inside `F:/tmp`, a junction into either;
- "the folder's path" is in no file and no output line, the application's own output included;
- "two plugins": V16 for `beta` asks for all of `beta`'s entries and changes no byte of `alpha`'s record;
- a record of version 2 is refused with both versions; "no plugin name" with its positive control.

**Implementation:** plan §3.11. Folder and file rules: `specs/krate-demo-phase14/evidence/u14-record.mjs:12-22`. Paths are compared by real path
(`isInside`, `src/project/paths.ts:7`). The folder is only listed and read. Notes: "deferred to the main loop at close: lane V16".
**Gate:** none; EV.

### T033: Collecting and judging the finished project

**Files:** new `evidence/acceptance-checks.mjs`, `evidence/acceptance-checks.test.mjs`.
**Needs:** T025, T014, T015. **Proves:** the check half of SC-011 (FR-017, FR-020, FR-021, FR-022, FR-023; R10, R14).

**Failing test first**, `acceptance-checks.test.mjs`:
- "the planted project passes": `evaluate` on `collectFacts` of T025's project and complete `ran` data has every ID of `PLANNED` with `pass: true`;
- one case per row and per fault of plan §7.7's table: copy, break one member of one file in the last segment, record again, collect, judge.
  The set of failed IDs equals the row's set **exactly**;
- "a missing fact fails its check": each member of `ran` removed in turn (`gate.*`, `cmd.*`, `s4.*`, `s9.video`, `system`, the exit codes in
  `regen.*`, the host processes in `cleanup`) fails exactly its checks, none passes on `undefined`;
- "step 5": a refused upload, one `not_sent`, one with fewer accepted entries than note events, a failed `audio` check (with `s6.capture`);
- "a segment without a log" is `log: null` and fails, it does not vanish;
- "the regeneration checks": `projectState` before and after with a new folder in `execution/runs`, one changed byte on disk, a changed hash in the
  manifest, a second segment changed;
- "every ID starts with its step or group" and `PLANNED` has all IDs of plan §3.12's table; "no plugin name" with its positive control.

**Implementation:** plan §3.12, "Three parts" and the check table. `collectFacts` and `projectState` read files only and start nothing;
`evaluate` is pure. Every file is read through the application's own reader where one exists. The number of note events comes from
`actions[].midi` and is used for nothing else (FR-020, last paragraph).
**Gate:** none; EV.

### T034: The acceptance record and its check

**Files:** new `evidence/check-acceptance.mjs`, `evidence/check-acceptance.test.mjs`, `evidence/acceptance.md`.
**Needs:** T024, T015. **Proves:** SC-012, and what SC-017 needs (FR-026, FR-027; R12).

**Failing test first**, on a planted record set of `alpha`:
- "a full record" gives `[]`;
- one case each: a missing row; an unknown row; a row without a link; a cited file that is missing; a B16, V16, A16 and U16 record that did not
  pass; a U16 record with five times `yes`, and one whose `pass` disagrees with its answers; a B16 and a V16 record of version 2; a trial
  without a confirmation;
- "the records belong together": `demoSha256` of V16, and of A16, for another file; U16's `videoSha256` of another video; records of two plugins;
  one of the four lanes not cited at all;
- "fixed citations": `G1`, `G2`, `G4`, `G5` without the trial, `S10` without U16;
- "the committed frame": `acceptance.md` as this task writes it has all 30 rows and is reported as open, one problem per row; the script exits 1;
- "no plugin name" with its positive control (the script, not `acceptance.md`).

**Implementation:** plan §3.13, `acceptanceProblems(text, { read, exists, checkTrial })`. `acceptance.md`: three tables with the row IDs `S1` to
`S10` (plan §19.5), `G1` to `G13` and `D1` to `D7`. The claims are the texts of the thirteen goals table in `specs/Krate-demo-roadmap.md:121` as
the rulings leave them, and of the clauses at its Phase 16 section, `D1` marked "outside the application". Every evidence cell says `open`. No
cell is filled by an agent: the main loop does it after U16 from the records.
**Gate:** none; EV.

---

## G5: The acceptance script (sequential)

### T040: `acceptance.mjs`, lane A16

**Files:** new `evidence/acceptance.mjs`, `evidence/acceptance.test.mjs`.
**Needs:** T026, T032, T033. **Proves:** the rest of SC-011 and of SC-022; what SC-014, SC-015 and SC-018 need (FR-017 to FR-024).

**Failing test first**, `acceptance.test.mjs`, with seams for the record root, the scratch root, the child runner, the listing and the process list. Nothing
but Node starts:
- "preconditions", exit 2, nothing written, no child started, one case each: a null member of the data file; a data file of version 2; no
  `--voices`; a missing voice file, a changed one, one too many; no V16 record, one for another `demo.json`; a trial without a confirmation; a
  demo file that is not the last round's; an unusable B16 record; a run configuration that is missing, without `seeds`, and with seeds that have no
  `sessionStartKeys`; a locked desktop; a busy machine; no FFmpeg; a one-segment edit that changes nothing; a narration edit with the same text;
- "every input is found" from the data file, the stored files and `--voices`, with an empty scratch folder and no trial project left;
- "the order" of the children equals plan §2.1: the no-AI check first; `run-configuration.json` in the project after `init` and before `metadata`;
  the planted error through `validate`, `run`, `export`; `preview` before `export`; the copies after the finished project; with `VOICE_FIRST` false `run`
  before `import-voice`;
- "fewer than two visible changes left" in the current snapshot stops before the first `run`; "a no-AI hit" stops before `init`;
- "a child that fails" ends the run with every later check counted as failed, a complete `result.json` and exit 1; "a segment that needs
  recording again" gets one `run --segment`, not two;
- "the verdict": all checks passed gives `pending-judgement` and exit 1; `--judge` with every answer yes gives exit 0 and `passed`; with a no, a missing
  answer, a failed check of the run or a changed frame file exit 1; `--judge` starts no child;
- "two data files in turn": the records of `beta` leave the listing of `alpha`'s record folders unchanged, `--judge` with a data file reads that
  plugin's record, and after V16 for `beta` `alpha`'s preconditions still hold;
- "the voice folder" is in no file under the record folder and in no output line; the word `<voices>` is there instead;
- "the replacement voice" takes the segment with the most freeze time left, and the FFmpeg arguments hold `apad=pad_dur=1000ms`; "a change that is too
  long" fails its check with a message that blames the change;
- "extraction" uses `select=eq(n\,<index>)` with the pair's index and no `-ss`;
- "no plugin name" with its positive control.

**Implementation:** plan §2.1 and §3.12, `main(argv, seams?)`; re-exports T026's and T033's functions. Children run through `runApp` and
`runChild` with plan §3.8's hang guards. The finished video exists before the copies are touched, and nothing later writes to the finished project
(DS9). Nothing is resumed: A16 starts again from its inputs. A process the script did not start is named and never ended. Notes: "deferred to the
main loop at close: lane A16".
**Gate:** none; EV.

---

## G6: Integration (sequential)

### T050: `lanes.md` and PENDING-CI

**Files:** new `evidence/lanes.md`.
**Needs:** G5. **Proves:** that every lane the spec needs has an entry.

In the form of `specs/krate-demo-phase15/evidence/lanes.md`: header, sources, phase base, shared rules, then one Field / Value table per lane with SC, why a
lane, what the user does first, the exact command, what it runs, the record, when it passes, what a red means, status `pending`.
`<data file>` is written out: `specs/krate-demo-phase16/evidence/acceptance-profundum.json`.

| Lane | SC | What the user does first | Command | Record |
|---|---|---|---|---|
| Manual page, once | input of T16 | Nothing. The main loop generates the site into `F:/tmp/krate-demo-phase16/site` (needs pandoc; `REPO` set as the tool's header says) and commits the page | `node tools/gen-site.js --out F:/tmp/krate-demo-phase16/site` | `evidence/projects/profundum/manual.html` |
| B16 | input of T16, A16 | Nothing. One capped build, alone on the machine; both install switches are OFF | `node .../lane-b16-build.mjs <data file>` | `records/lane-b16-profundum/result.json` |
| T16 | SC-013 | Chooses an LLM; fills in the request; gives pack, whole manual and request to a fresh chat; saves every reply whole; sends back only `message.txt`; reads outline and narration after `finish` | `node .../trial.mjs start <data file>`, `round <reply>`, `feedback <text file>`, `finish`, `confirm`, `--check` | `specs/krate-demo/trials/<date>-profundum-phase16-<n>/` |
| Data file | input of V16, A16 | Nothing. The main loop fills in the four null members | none | `evidence/acceptance-profundum.json` |
| V16 | input of A16 | Records one file per entry into a folder outside the repository and `F:/tmp`, and keeps it | `node .../v16-voice.mjs prepare <data file>`, then `check <data file> <folder>` | `records/lane-v16-profundum/record.json` |
| A16 | SC-014, SC-015, SC-018 | Unlocks the desktop, turns notifications off, leaves mouse and keyboard alone | `node .../acceptance.mjs <data file> --voices <folder>`; the main loop answers `judgement.md`; `node .../acceptance.mjs <data file> --judge` | `records/lane-a16-profundum/` |
| U16 | SC-016 | Watches the whole video with sound, answers six questions, names a folder to keep the project | `node .../lane-u16.mjs <data file>`, then with `--keep <folder>` | `records/lane-u16-profundum/record.json` |
| Acceptance record | SC-017 | Nothing. The main loop fills in `acceptance.md` from the records | `node .../check-acceptance.mjs` | its output, quoted in `compliance.md` |
| CI | SC-019 | Opens the roadmap's one pull request | `demo-ci.yml` | log lines in `compliance.md` |

Also in the file:
- **Order and restarts** (plan §10, spec "Order" and "Restarts"): Phase 14's U14 and C14 with the ruling on them and Phase 15's A15 and U15 come before
  A16; B16, T16 and V16 do not wait for them. B16 again when its paths changed. A code fix after A16 repeats A16 and U16 only. A "no" in U16 is a
  question to the user. A red bar in T16 corrects the format text or the catalog, never the file or the bar (FR-016). `F:/tmp` is not cleaned
  between V16 and the end of U16. No record names the user's folders.
- **`Ctrl+C` through the launcher** has not been tried. If the user tries it in A16's desktop session, before the script starts, the result is noted here
  and the guide's sentence corrected (plan §11).
- **PENDING-CI:** SC-019, workflow `demo-ci.yml`, job `orchestrator-windows`, steps "vitest" (`:89`), "no-ai check" and "plugin-names check"
  (`:172-206`). It stays pending until the user opens that pull request. `build-windows` and `test-windows` are not needed: no compiled file changes.
- **Not needed, with the reason:** pluginval, `tools/gen-screenshots.js`, clang-tidy, the CPU lane, a timing lane (no plugin and no C++ change, no
  timing SC).
**Check:** every script named exists and passes `node --check`; every command is a repository-relative line; no path of a user folder is in the file.
**Gate:** none.

### T051: Closing

**Files:** new `evidence/records/closing.md`; any file of rule 1's fence only to fix a red of step 1.
**Needs:** T050. **Proves:** SC-010, SC-011, SC-012, SC-021, SC-022, SC-023 together on the finished set; SC-018's local half; the fence.

1. **Evidence tests, whole:** `node --test "specs/krate-demo-phase16/evidence/*.test.mjs"`, output to a log under `F:/tmp/gate/`. Fix the root cause of a
   red in the script it belongs to, its failing case first. A module whose cases and sources did not change since its task's green run needs no
   second look.
2. **No-AI check:** `node tools/lint-demo-no-ai.js --self-test` and `node tools/lint-demo-no-ai.js --root specs/krate-demo-phase16/evidence`.
3. **Repository lints:** `node tools/lint-serial-test-runs.js`, `node tools/lint-test-scope.js`, `node tools/lint-tidy-scope.js`,
   `node tools/lint-gate-mirrors-ci.js`. No C++ and no plugin changed, so `lint-odr` and the plugin lints are not reached.
4. **CI workflow:** no change. Show it: `git diff --stat <phase base> -- .github tools` is empty, and the glob in `vitest.config.ts` finds the four new
   files (`npx vitest list --filesOnly` in `apps/krate-demo`, or the gate's log).
5. **Fence:** `git status --porcelain=v1 --untracked-files=all` against rule 1 and T001's starting status; `git diff <phase base> --
   apps/krate-demo/package.json apps/krate-demo/package-lock.json` is empty; no file under `specs/krate-demo/trials/` changed; no media file is new.
6. **Scratch:** delete `F:/tmp/krate-demo-phase16/`. Leave `F:/tmp/krate-demo-phase14/` and `F:/tmp/krate-demo-phase15/` alone, and never run
   `tools/clean-test-output.js`, which empties `F:/tmp`.
7. `closing.md`: phase base, each command with its last lines, the lanes deferred to the main loop with their commands, PENDING-CI.
**Gate:** ORCH (closing group).

---

## Notes for the comply step

- The rows are judged by `spec.md` **after T002**, so with R1 to R14.
- SC-010 to SC-012 and SC-021 to SC-023 are in no gate. The compliance stage runs the glob of T051 step 1 once itself and quotes its lines.
- SC-013 to SC-016 are **pending lanes**; SC-017 is pending until U16 passed; SC-018 has a local half (T051) and counts only with A16's record; SC-019 is
  **PENDING-CI**. None is a pass before its record or log line exists.
- `evidence/projects/profundum/manual.html` is missing at the end of the build stage. That is the lane "Manual page", not a gap in a task; `trial.mjs
  start` refuses without it.
- `acceptance.md` has 30 open rows at the end of the build stage, and `check-acceptance.mjs` exits 1. That is right until U16 is done.
- `trial.json.runConfigurationSha256` and the stored run configuration (correction 2) are not in plan §3.10's list. They follow from FR-015 and R10.
- FR to SC: plan §7.5, read with correction 3.
