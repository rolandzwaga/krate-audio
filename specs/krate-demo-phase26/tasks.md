# Tasks: Krate Demo Phase 26, Automated Quality Checks

**Spec:** `specs/krate-demo-phase26/spec.md` (DS1 to DS12, FR-001 to FR-052, SC-001 to SC-026).
**Plan:** `specs/krate-demo-phase26/plan.md` (0 corrections C1 to C9, 0.1 texts R1 to R9, 1.1 measurements, 2.1 order of `check`, 3 modules, 4 contracts, 6 safety, 7 tests,
8 integration, 10 lanes, 12 PD1 to PD14).
**Roadmap:** `specs/Krate-demo-roadmap.md`, Phase 26.
**Date:** 2026-12-27. **Branch:** `feat/krate-demo`. HEAD at writing: `5d38ff79a`.
**Status:** DRAFT task list. Nothing is implemented, built or run. **Platform:** Windows only.

**THE APPLICATION CONTAINS NO AI:** no model call, no speech service, no MCP server, no network call. A task that would add one is defective.

---

## How to read this file

- Groups run in order. A group marked **[P]** runs its tasks at the same time. Each of its tasks creates new files, or edits an existing file (or a placeholder of this phase) that is no barrel,
  configuration, schema, common test helper or workflow file and that no other task of the group touches. File lists are pairwise disjoint within a [P] group. This is the reading of [P] that Phases 12, 14 to 18, 22 and 23 used.
- **Every edit of a shared file is in a sequential group:** `.gitattributes`, `spec.md` and the roadmap in G1; contracts, `package.json`, `demo-ci.yml`, `guard-ci-gates.js`, `kinds.ts`, `usage.ts`, `run.ts`, `help.ts`,
  `assembly-inputs.ts`, the pinned-list tests and the common test helpers in G2. G2 also writes **every module of `src/quality/` as a compiling placeholder with its final signature**, so G3 and G4 are parallel.
- Each task is the executor's binding instruction. Where it names a section of `plan.md`, a PD or an SC row, **that text binds the task as if copied here**, as amended by "Corrections to the plan".
  Every clause of the SC row that a task proves is an assertion.
- **Canonical order: failing test → implement → zero warnings → tests pass.** This phase has no probe task, so there is no exemption.
- Paths without a prefix are below `apps/krate-demo/`. `EV/` = `specs/krate-demo-phase26/evidence/`, `P16/` = `specs/krate-demo-phase16/evidence/`.
- **Find code by its name, not by a line number.** The plan's line numbers are of `5d38ff79a`, before Phases 25, 22, 23, 19 and 20. `EV/records/start.md` (T001) says what they changed; read it before every task.
- **Phase 22 raises the longest run from 10 to 128 minutes** (its FR-003, user ruling of 2026-12-27). So the sound of the finished video is read in parts from the file in the work folder: `decodeSound` and `findPlace` MUST NOT hold it whole.
  T001 records the changed signatures before G2 freezes them.

### Preconditions the main loop meets before the build stage

1. **Phases 25, 22, 23, 19 and 20 are built and committed, in that order.** Without Phase 22 (`src/assembly/publishing.ts`, `src/cli/export-preset.ts`) the build stops at T001 (FR-051).
2. `spec.md`, `plan.md` and this file are committed. `git status --porcelain -- apps/krate-demo` is empty.
3. `apps/krate-demo/node_modules` exists. FFmpeg 9.1 or newer is installed (only G7 and the lanes need it).
4. No two phase workflows run in this working tree at the same time.
5. `node tools/clean-test-output.js --apply` does not run before lane D26 has passed: it empties `F:/tmp`, where the kept reference projects lie.

### Dispatch instructions (read before converting this file into groups)

- **`native_targets`:** `[]`. **`test_targets`:** `[]`. **`plugins_touched`:** `[]`. No `gate_prefix`, no `build_tree`. No C++, CMake or plugin file changes, and no C++ test executable is added, so there is no scan-root task.
- **`parallel=true`:** G3, G4, G6. **Sequential:** G1, G2, G5, G7, G8.
- **Gate per group:** G1: none. G2: ORCH and TOOLING. G3 to G7: ORCH. G8: the closing gate (ORCH and TOOLING; the native lane has no file of this phase).
- **No gate lane reaches files under `specs/`.** A task that writes or changes an evidence script runs lane EVID on it and quotes the last lines. T082 runs all of them together.
- **Planned stop:** T001, when Phase 22's code is missing. Any task also stops (`blocked`) when it needs a frozen signature changed, a bar changed, an assertion dropped, a path outside rule 1, C++ or a plugin change, or a ruling that neither
  spec nor plan holds.

### Rules every task obeys (a task that breaks one is defective)

1. **Scope fence.** Only the paths of the tasks' **Files** lines change. **Never:** `plugins/`, `dsp/`, `host/`, `fixture-plugin/`, `patterns/`, `authoring/` (so no `FORMAT.md`, `AUTHORING.md` or example), `publishing/` (the five shipped presets), `.claude/`,
   any `CLAUDE.md`, `package-lock.json`, the dependencies, the tsconfig, lint and vitest configurations, `src/validator/`, `src/engine/` (except `jobs.ts` in T013), `src/capture/`, `src/narration/`, every existing contract that T010 does not name, any file of another phase's folder.
2. **Never the user's real setup.** Tests use generated media, committed snapshots and fakes in a temporary folder (`useTempDir`). No gate test starts a host, a plugin, FFmpeg, a window or the network, or reads a system VST3 folder, `ProgramData`, the user's
   settings or a kept project. The cases with a real FFmpeg lie in `tests/assembly-real/`: opt-in, off by default, run only by `npm run test:assembly`.
3. **Never a lane of the main loop or the user** ("Lanes" below). The task writes the script, tests its rules on planted input, and returns done with the note "deferred to the main loop at close: run `<script>`". The same for any measurement longer than about
   five minutes.
4. **Test edits.** No assertion is dropped, loosened or skipped. A task that removes or changes a line of a test file which exists at the phase base puts the row `file | removed lines | reason` into its notes. T080 collects them in `EV/test-edits.md`. (No parallel task writes that file.)
5. **No total is pinned.** No new or changed test fixes a number of kinds, rules or commands that another phase changes too. It compares with the code's table.
6. **No bar is moved.** Every number of plan 3.1 stands. A red that only another number could satisfy is `blocked`, with the measurement.
7. **No real name in code.** No name of a real plugin, or of its parameters or presets, in `src/`, `contracts/`, `publishing/` or `GUIDE.md`. Texts use `example_synth`. Under `EV/` real names are allowed.
8. **Meaning, not position.** No coordinate in the demo file, a report or a message. Nothing generates input. No report holds an absolute path or a user name.
9. **No digest over float samples**, in a test or in the code. Sound is compared by level, by spectrum or by null depth.
10. **Evidence scripts:** ES modules for Node 24, built-ins only (the application's modules through `loadApp`), nothing runs on import (`import.meta.main`), no stdin, no socket. Each exports its pure functions and `main(argv, seams)`. Exit 0 = passed; 1 = a check
    failed; 2 = usage or a missing precondition with nothing started. The last line is `<lane>: PASS <n>/<n> checks` or names the check. Tests: `fs.mkdtempSync`, that folder deleted by its full name, no wildcard.
11. **What a [P] task may run,** from `apps/krate-demo`: `npx tsc --noEmit -p tsconfig.json` (it judges only errors in its own files), `npx eslint --max-warnings 0 <own files>`, `npx vitest run <own tests>`; and EVID on its own scripts. The full suite is the gate's
    work. Another task's half-written file is no finding.
12. **Red first.** Each new case is run before the implementation and its red is quoted in the notes. Where the code is there already, the task shows the red with a planted wrong input and says so.
13. **Private data.** No file holds a user name, a machine name or the path of a user folder. The voice files are AI-generated: a file says "the voice files" and names no person.
14. **Scratch** is a new folder of the task's own below `F:/tmp/krate-demo-phase26/`, deleted by its full name. Never a wildcard, never a file of someone else, never another phase's folder below `F:/tmp`.
15. **Zero warnings** in tsc, eslint and vitest; no suppression without a one-line reason. No commit, no push, no CI trigger: the main loop and the user do those.
16. A **placeholder** throws `new Error('not implemented yet (Tnnn)')`, has its final signature and passes tsc and eslint. No placeholder is left after G5.

### Lanes (referenced by every task)

- **ORCH** (orchestrator lane), from `apps/krate-demo`: `npm run typecheck`, `npm run lint`, `npm test`, `npm run test:contracts`, `npm run check:no-ai`, `npm run check:plugin-names`.
- **TOOLING:** `node --check tools/hooks/guard-ci-gates.js`, `npx --yes yaml@2.6.1 valid < .github/workflows/demo-ci.yml`, `node tools/lint-gate-mirrors-ci.js --self-test`, `node tools/lint-gate-mirrors-ci.js`, `node tools/lint-serial-test-runs.js`,
  `node tools/lint-test-scope.js`, `node tools/lint-tidy-scope.js`.
- **EVID,** run by the task itself from the repository root: `node --check <script>`, `node --test <its .test.mjs>`, and `node tools/lint-demo-no-ai.js --root specs/krate-demo-phase26/evidence` (without `--root` the lint does not read lane scripts).
- **FFMPEG,** opt-in, agent-run, alone on the machine: `npm run test:assembly` (T070 only).
- **NATIVE:** nothing in this phase.
- **Main loop or user only:** R26, B26, D26, S26, U26, CI. T081 registers them.

### Corrections to the plan made in this list (binding; every assertion of plan section 7 is kept)

1. **The order of plan 8.5 is regrouped by dependency,** not by theme. Each step's content is kept: step 0 = G1; 1 = T013, T014, T020 to T023; 2 = T010, T011; 3 = T012; 4 to 6 = G3, G4; 7 to 9 = G4 (tests), G5; 10 = T063, T070; 11 = T060; 12 = T061, T062; 13 = T028, T041 to T044, T081; 14 = G8.
2. **`npm run test:assembly` runs once, in T070,** with Phase 15's, 22's and 23's cases in the same run, in place of a run after each of steps 1, 5 and 6. Nothing between G3 and G7 is closed by it, and the gate's tests cover the moved code.
3. **"The committed fixture projects" of SC-008 and SC-012 are projects that the test helpers build.** No `project.json` is committed below `apps/krate-demo`. The stored `status` texts are made from the helpers' projects by the unchanged code (T002).
4. **The command's tests are in files of their own,** so that the tests are written while the modules are: `quality-causes`, `quality-command`, `quality-refusals`, `quality-report`, `quality-compare` and `quality-gate.test.ts` drive the commands. The pure halves are in
   `quality-report-build`, `quality-compare-rules` and `quality-gate-rules.test.ts`.
5. **New cases for changed modules of `src/assembly/` are in new files** (`ffmpeg-data`, `inspect-video`, `finished-sound.test.ts`), so the existing tests of these modules stay byte for byte as they are.
6. **Six signatures of plan section 3 get what their own text needs** (frozen by T011):
   - `judgePicture` returns `{ findings, notDone }`, because a shot can make a watch `not_done` only after the frames are seen (FR-049);
   - `judgeSound` gets a last argument `voices: ReadonlyMap<string, readonly ClippedRun[]>` for `voice_clipped`, and `measured` also has `peakAtMs`; `sound.ts` also exports `recordingLevels(wav, segment): RecordingLevels` and `peakMs(samples, channels, rate)`;
   - `difference.ts` also exports `differenceFindings(segment, groups, features): { findings, notDone }`, the table "Findings" of plan 3.4;
   - `alignment.ts` also exports `judgePlaces(facts, places): { findings, notDone }`, the rule `sound_out_of_place` of plan 3.8;
   - `src/quality/picture-area.ts` (new) exports `pictureAreas(facts): { crop: Placement; areaAt(frame: number): PictureArea }`. T011 writes the form without Phase 23, whole and real; T061 adds the shots.
7. **What has no place in time has no `atMs`:** `loudness_off` and `video_broken` are about the whole file. "With the time within 100 ms" in SC-015 is asserted for every finding that has a time. `sound_clipped` for the video names the place of the largest sample of the finished sound.
8. **`facts.ts` reads the members of Phases 23, 25 and 20 in T024,** as `start.md` lists them, because it is the only reader (PD3). The rules that use them come in T061 and T062.
9. **SC-013 is split by owner:** schemas and fixtures T010; "every measurement, none `null`" and "no absolute path" T038; `GUIDE.md` against the source T060.

### Expected reds, by gate

| After | Red and expected | Anything else red |
|---|---|---|
| G1 | no gate | |
| G2 | none. Placeholders are not called by any test | a defect |
| G3 | none | a defect |
| G4 | every case of `quality-causes.test.ts` (T036) except the comparison of causes with fixtures; `quality-command`, `quality-refusals` (T037); `quality-report.test.ts` (T038) except "every rule ID is new"; `quality-compare.test.ts` (T039); in `quality-gate.test.ts` (T040) the cases that expect a refusal by the gate, the mark in the list of presets, and every case that makes its report with `checkCommand`. All fail in the case itself: by the placeholder's text `not implemented yet (T050)` or by an assertion, never as a load or type error | a defect |
| G5 to G8 | none | a defect |

### Dependency overview

```
G1      T001 start check, spec texts, roadmap row → T002 stored status texts
G2      T010 contracts, globs → T011 bars, schemas, frozen signatures → T012 kinds, status → T013 command line, shared steps
        → T014 write-files → T015 test helpers
G3 [P]  T020 onData · T021 inspectVideo · T022 measureFinishedSound · T023 FFT, spectrum · T024 facts · T025 leftovers · T026 report, text
        T027 gate rules · T028 lane-common
G4 [P]  T030 difference (T023) · T031 sound (T023, T024) · T032 alignment (T023, T024) · T033 picture (T024, T025) · T034 tools (T020)
        T035 compare rules (T023) · T036 to T040 command tests (red) · T041 lane B26 · T042 lane U26 · T043 lane R26 · T044 lane D26 (T028)
G5      T050 check → T051 --against, previous, regression → T052 the publishing gate
G6 [P]  T060 GUIDE · T061 Phase 23 rules · T062 Phase 25 and 20 rules · T063 real-FFmpeg cases (written, not run)
G7      T070 npm run test:assembly, red to green
G8      T080 test-edit audit, lints, CI → T081 lanes.md, PENDING-CI → T082 closing checks
        --- main loop: commit; R26 → B26 → D26 → (user) U26 → (after Phase 18) S26 → (user) CI ---
```

### SC → task map

| SC | Test or red case | Implemented by | Proven by |
|---|---|---|---|
| SC-001 | T036 | T030 to T035, T050, T051 | ORCH |
| SC-002, SC-003 | T030 | T023, T030 | ORCH |
| SC-004 | T025 | T025 | ORCH |
| SC-005, SC-025 | T038 | T026, T050 | ORCH |
| SC-006, SC-007 | T037 | T013, T026, T050 | ORCH |
| SC-008 | T002, T012 | T012 | ORCH |
| SC-009, SC-010 | T035, T039 | T035, T051 | ORCH |
| SC-011 | T027, T040 | T010, T027, T052 | ORCH |
| SC-012 | P22's `assembly-default-unchanged.test.ts`, unchanged | T013, T020 to T022, T052 | ORCH |
| SC-013 | T010, T038, T060 | T010, T011, T060 | ORCH |
| SC-014 | `package.test.ts`, unchanged; T080 | every task | ORCH, EVID |
| SC-015 to SC-017 | T063 | T031 to T034, T050 | FFMPEG (T070) |
| SC-018, SC-019 | T043 (rules) | T043 | lane R26 |
| SC-020, SC-021 | T041, T044 (rules) | T041, T044 | lanes B26, D26 |
| SC-022 | T043 (rules) | T043 | lane S26, pending until Phase 18's A18 and U18 |
| SC-023 | T042 (rules) | T042 | lane U26 (user) |
| SC-024 | none possible | T010 | PENDING-CI |
| SC-026 | none possible | T001, T061, T062, T082 | compliance reviewer |

**FR → task.** FR-001: T013, T060. FR-002: T013, T050. FR-003: T013, T050. FR-004: T013, T037. FR-005: T012. FR-006: T010, T026, T050. FR-007: T011, T026. FR-008: T026, T038. FR-009: T026, T063. FR-010: T014, T026, T037. FR-011: T021. FR-012: T022, T031, T060. FR-013, FR-014,
FR-018: T031. FR-015 to FR-017: T033, T034. FR-019: T025. FR-020, FR-021: T032. FR-022: T024, T026. FR-023, FR-025, FR-027 to FR-030: T030. FR-024: T024, T030. FR-026: T023. FR-031 to FR-037: T035, T051. FR-038, FR-043: T010, T052. FR-039 to FR-041, FR-044: T027, T052. FR-042: T013, T052.
FR-045: T010, T011. FR-046: T011, T060. FR-047: T060. FR-048: rules 1 and 7. FR-049: T024, T061, T062. FR-050: T026, T030, T033, T038. FR-051, FR-052: T001.

---

## G1 — Start (sequential)

### T001 — Start check, spec texts, roadmap row

**Files:** new `EV/records/start.md`; `specs/krate-demo-phase26/spec.md`; `specs/Krate-demo-roadmap.md` (one table row); `.gitattributes`. **Proves:** FR-051, FR-052; SC-026 (evidence). **Text:** plan 0.1, 8.5 step 0.

1. `git status --porcelain -- apps/krate-demo` is empty, else `blocked` with the names. `src/assembly/publishing.ts` and `src/cli/export-preset.ts` exist, else `blocked`: "Phase 22 is not built (FR-051)". Nothing is written before both hold.
2. `start.md`: exactly one line `## Phase base: <40 hex>` with `git rev-parse HEAD`; the commit of Phase 22's code (`git log --format=%H -1 -- apps/krate-demo/src/cli/export-preset.ts`); the changed and untracked files of `git status --porcelain` by name, which are not this phase's work.
3. `start.md`, one table per phase (25, 22, 23, 19, 20): is its code in the tree, by which file or member, and what it changed of each name of plan 8.5 step 0: `resolveSegment` and its arguments, `ResolvedSegment`, the log's `actions`, `Piece`, `ToolJob`, `checkVideo`, `writeFilesAtomic` (its file and signature),
   `withAssemblyProject`, `ReadyProject`, `ARTIFACT_KINDS`, `withStale`, **the exact option set of `export`** (SC-011 compares with it), `loadRenderConfiguration` and `effectiveSettings`, `kindOf` and the call kinds of `tests/helpers/fake-ffmpeg.ts`, the FFT of `src/assembly/strip.ts` (its signature word for word), the contract globs of `package.json`. Each
   answer quotes the present declaration with file and line. A phase that is missing gets "not in the tree" with the command that shows it.
4. A change that breaks a frozen signature of plan section 3 is named under "Differences", with the smallest adaptation. A difference that would need another behaviour than the spec's is `blocked`.
5. Put R1 to R9 of plan 0.1 into the rows of `spec.md` that they name, in the plan's words. Nothing else in the spec changes, and no bar is moved.
6. The roadmap's row `| 26 | 16 |` in the table of edges becomes `| 26 | 16, 18, 22 |`. Find it by its text; nothing else in the roadmap changes.
7. `.gitattributes`: `apps/krate-demo/tests/fixtures/quality/** text eol=lf` and `apps/krate-demo/contracts/quality/fixtures/** text eol=lf`, with a comment that names this phase.

**Verify:** `git check-attr eol -- apps/krate-demo/tests/fixtures/quality/status/x.txt` prints `lf`. `git diff --stat` names only the three existing files. **Gate:** none.

### T002 — The `status` texts of the phase base

**Files:** new `EV/write-status-texts.mjs`; new `tests/fixtures/quality/status/{projects.ts,README.md,*.txt}`; new `tests/unit/quality-status.test.ts`. **Proves:** SC-008, first sentence. **Text:** plan 7.2 row 008; correction 3.

Runs **unchanged** application code: the script reads the phase base from `start.md` and exits 2 when `git diff --quiet <phase base> -- apps/krate-demo/src` is not clean. No later task writes the texts again.

**Test first.** `quality-status.test.ts`, red while the texts are missing: "without a report `status` prints what it printed": one case per project of `projects.ts`; the output of `statusCommand` equals the stored text byte for byte after the project's temporary folder is replaced by one fixed word on both sides; "a planted difference": one changed state in memory fails the comparison.

**Implement.** `projects.ts` (no vitest import, so plain Node runs it) names the projects: `buildFixtureProject` with its defaults; `buildAssemblyProject` as built; the same after `recordAssembled`; the same with a changed `render-configuration.json`. The script builds each in a folder from `fs.mkdtempSync`, writes the text and deletes the folder by its full name. `README.md`
names the commit. If a text holds another value that changes from run to run, `projects.ts` exports the one function that replaces it, and script and test both use it.

**Gate:** none of its own; the task runs `npx vitest run tests/unit/quality-status.test.ts` and EVID (`node --check`) and quotes them. G2's gate runs it again.

---

## G2 — The shared surface (sequential)

All contracts, tables, pinned lists, command-line files and common helpers, and a placeholder for every module. These tasks edit files that many later tasks read, so they run one after the other and first.

### T010 — Contracts and the contract folder in three places

**Files:** new `contracts/quality/{quality-report,regression-report}.schema.json`, `contracts/quality/quality.test.mjs`, `contracts/quality/fixtures/{valid,invalid}/**`; `contracts/assembly/publishing-preset.schema.json` and new files in that schema's fixture folders; `package.json` (`test:contracts` only); `.github/workflows/demo-ci.yml` (step "contract tests" only);
`tools/hooks/guard-ci-gates.js` (`NODE_SUITES` only). **Proves:** FR-045, FR-038 (shape); SC-013 (schemas). **Text:** plan 4, 8.1, 8.3, C8.

**Test first.** `quality.test.mjs`, in the form of the other contract tests (one strict `Ajv2020`): each file in `valid/` is accepted and each in `invalid/` refused, the folders are not empty, and an invalid file fails **at the member its name says**.
- Valid: a clean, a not clean and an incomplete quality report; one with a repeat; two regression reports. One has `bars` with a changed number and still is valid (plan 4, last paragraph but one).
- Invalid, one fault each: no `schemaVersion`; `schemaVersion` 2; an unknown member at the top, in a finding, in a check, in a segment; an unknown rule, verdict, reason, outcome; 28 bands; a hash of 63 digits; an absolute path; a regression report with an `outcome`.
- Publishing preset: `"requireCleanReport": true` and `false` are valid, `"yes"` is refused; Phase 22's own fixtures stay as they are.

**Implement.**
- Both schemas closed at every level, version 1, `$id` `urn:krate-demo:quality-report:v1` and `urn:krate-demo:regression-report:v1`. Every member of FR-006, FR-023, FR-032, FR-035 and plan 3.10 is there. **The enums of rule, cause, verdict, reason and check are written out;** the reasons are the closed list of FR-029 with `not_in_snapshot` (R8). A measurement
  whose check was not done is `null`. A project path is a relative path with `/`; the pattern refuses a drive letter, a back slash and a leading `/`.
- No product plugin is named: fixtures use `example_synth`.
- The glob `"contracts/quality/*.test.mjs"` goes to the end of the list in `package.json`, `demo-ci.yml` (with "quality" in both texts of that step) and `guard-ci-gates.js`, after what earlier phases added.

**Gate:** ORCH (`contract-globs.test.ts` finds the glob by itself), TOOLING. `package-lock.json` is unchanged.

### T011 — Rules, bars, reading a report, and every signature

**Files:** new `src/quality/{bars,schemas,facts,spectrum,difference,leftovers,tools,sound,alignment,picture,picture-area,report,text,compare,gate}.ts`; new `src/assembly/fft.ts`; new `tests/unit/{quality-bars,quality-schemas}.test.ts`. **Needs:** T010.
**Proves:** FR-007 (IDs), FR-045 (version), FR-046. **Text:** plan 3.1 to 3.10, 3.12, 3.13, PD12; corrections 6 and 8.

**Test first.**
- `quality-bars.test.ts`: `CAUSES` equals, row by row, a literal table made from the spec's three tables (parts B, C, `runs_differ`), with cause and severity; `BARS` has the names and numbers of plan 3.1; the numbers that an earlier phase owns are equal to that phase's constant (`LIMITS.simultaneousWindowMs`, `FIXED_BARS.maxDropRatio`, `rmsWindowMs`, the floor of -60 dBFS), compared with
  the import; no rule ID is in the validator's registry; every `fixHint` is a whole sentence without a number.
- "one table": rules, causes, checks, verdicts and reasons of the schema of T010 equal the source's, both ways, and one planted extra on each side is found. No other file of `src/quality/` holds a literal of a bar that decides a finding: the test scans for `-60`, `0.98`, `0.15`, `1.5`, `-80`, `-50`, `10000` outside `bars.ts`, comments removed, and is shown to fail on a planted line.
- `quality-schemas.test.ts` for `readQualityReport`: `ok` with the SHA-256 of the file; `none`; `other_version` with what was found, **also when the rest of the file is not valid**; `other_bars` with the names of the bars that differ, are missing or are more; `unreadable` for no JSON, a schema fault and a folder in place of the file. It never rejects.

**Implement.** `bars.ts` and `schemas.ts` whole (one strict `Ajv2020`, modelled on `src/assembly/schemas.ts`); both schemas can be checked before writing. Every type of plan section 3 with the six changes of correction 6, `not_a_parameter_change` and `not_in_snapshot` in `NotMeasured`. All functions are placeholders that name their task, except `pictureAreas`, whose form without shots
is real: the crop is the assembly's plugin placement, `areaAt` gives the whole crop, nothing covered, one view. If Phase 23's `Piece` or placement differs from plan 3.9, use the form in `start.md` and say so. `SegmentFacts` and `ProjectFacts` get optional members for what Phases 23, 25 and 20 add, named in `start.md`; without the phase there is none.

**Gate:** ORCH.

### T012 — Two kinds, and `status`

**Files:** `src/project/kinds.ts`, `src/project/record.ts` (the comment only, if it still holds a number), `contracts/project/project.schema.json`, its fixtures if a list of kinds stands there; `src/cli/status.ts`; `tests/helpers/fixture-project.ts`; `tests/fixtures/quality/status/projects.ts`;
`tests/unit/{quality-status,rules-table,capture-paths,manifest,record,assembly-status}.test.ts` and every other test that pins the list of kinds (Phase 23 found `trace`, `regenerate` and `workflow-chain.test.ts`). **Needs:** T002, T011. **Proves:** SC-008; FR-005. **Text:** plan 3.12, 7.4, C7.

**Test first.** `quality-status.test.ts` gets: with both reports recorded, `current`; after a change to **each** input of the quality report (`validation-report`, `narration-track`, `subtitles`, `assembly-config`, `final-video`, an `execution-log`, a `plugin-audio`, a `screen-recording`) and after a changed render setting it is stale, one row each; after a new quality report with other content the
regression report is stale; an edited report is `modified`; `quality/quality-report.previous.json` is in no line. `assembly-status.test.ts`: a changed setting makes assembly, video **and both reports** stale, with the same reason, and Phase 22's keyed `published-*` lines are what they were. `rules-table.test.ts`: the two rows, paths and inputs.

**Implement.** The two rows after the last one of the tree, not keyed. The two values in the schema's `kind`, not in `keyedKind` or `replayKind`. `withStale` carries the reason over to both reports only when they are recorded and not missing. The fixture project records the two new entries by default, with an option to leave them out; `projects.ts` uses that option, so the stored texts of T002
stay byte for byte.

**Gate:** ORCH.

### T013 — The command line and the shared steps

**Files:** `src/cli/{usage,run,help,assembly-inputs,validation-inputs}.ts`, `src/engine/jobs.ts` (the union only); new `src/cli/check.ts` (placeholder); `tests/unit/cli.test.ts`; new `tests/unit/check-inputs.test.ts`. **Needs:** T011.
**Proves:** FR-001 (command), FR-004 (work folder), FR-042 (steps). **Text:** plan 3.11, 3.12 last bullet, PD9.

**Test first.**
- `cli.test.ts`: `check p` and `check p --against q` parse to exactly these members; `--against` twice, without a value, a second project and an unknown option are usage errors with `CHECK_USAGE` and exit 2; `--help` has the line; the list of commands has `check`.
- "the options of `export`": `parseCommand` hands `EXPORT_OPTIONS` to `parseArgs`, and its names equal the set of `start.md`. A planted extra option fails.
- `check-inputs.test.ts`, `withAssemblyProject` with the command `check` and a work function of the test: `quality/.work` is emptied before and removed after the work, at a success, a rejection and a stop, and a file in `render/.work` is untouched; a project with a faulty recording reaches the work with its lines in `recordingLines` and prints none; the same project with `export` and `preview` prints the
  lines, ends with 1 and never calls the work, and its `recordingLines` are empty for a good one; `projectDir` is absolute; the lock is held during the work and gone after it.
- Unchanged and green: `assembly-inputs.test.ts`, `assembly-failures.test.ts`, `assembly-cli.test.ts`.

**Implement** as the table of plan 3.11. `check` is in `AssemblyCommand`, `OwnCommand`, `CommandName`, `lockHeldLine` and `failureLine`. The work folder is an argument with the default of today. `checkCommand` has its final signature and is a placeholder (T050); `CheckDeps` is exported.

**Gate:** ORCH.

### T014 — One function that writes files whole

**Files:** new `src/project/write-files.ts` and `src/cli/metadata.ts`, or, when an earlier phase moved the function already, that file; new `tests/unit/write-files.test.ts`. **Needs:** T001. **Proves:** FR-010 (the step). **Text:** plan 3.10 "Writing"; `start.md` row `writeFilesAtomic`.

**Test first.** Two files in one call are both there; a failure of the first and of the second rename through the write seam leaves both targets as they were, or absent when they were not there, and no temporary file; strings and bytes; a busy target is tried again as today. `metadata-cli.test.ts` stays unchanged and green.

**Implement.** Move the function with its signature (Phase 22's: `string | Uint8Array`), and add the write seam `RenderFs` as an optional last argument with the default of today. No behaviour of `metadata` changes. If an earlier phase has already moved it and it has a seam, only the test file is written; say so.

**Gate:** ORCH.

### T015 — Test helpers

**Files:** new `tests/helpers/{quality-project,quality-sound,quality-facts}.ts`; `tests/helpers/fake-ffmpeg.ts`; new `tests/unit/quality-helpers.test.ts`. **Needs:** T011, T012. **Text:** plan 7.1.

**Test first.** `quality-helpers.test.ts`:
- `buildFinishedProject(dir)`: `status` calls every artifact of the video's chain `current`; the real `unfinished` checks of today (`exportRefusals`, `recordingProblems`, `staleArtifacts`) find nothing; the log is accepted by `readExecutionLog`, and its `midi` samples fall on the starts of the generated notes in the WAV. The same with each option.
- `quality-sound.ts`: the same seed gives the same samples; a gain of 1.5 dB and one band raised by 6 dB measure as that with an RMS and a one-bin DFT inside the test.
- Fake FFmpeg: `finished sound` writes the mix the assembly describes (a recording's click lies at its place in the video, a hold is silent, the voice is there); `frames` gives `totalFrames` frames of the crop's size, none black, and each planned change is seen; both can be replaced per test; `assemblyOf` finds `render/` from `quality/.work`; an unknown call still throws; every kind of
  today answers as before (`assembly-helpers.test.ts` unchanged).

**Implement.**
- `quality-project.ts` on top of `buildAssemblyProject` and `recordAssembled`: recordings of 320 x 200, options for notes, changes, presentation actions, voices (level, clipping, silence at the start), `featureIds`, review flags, a snapshot with or without a presentation schema; and `replaceArtifact` that changes a file and records its hash again, with the sentence of FR-011 that no command does this.
- `quality-facts.ts`: `segmentFacts(options)` and `projectFacts(options)` make the plain objects of plan 3.2 without a file, so the pure modules of G3 and G4 are tested without `facts.ts`.
- `quality-sound.ts`: tones and noise from a seeded generator, gain by time and by band, note by note. No vitest import in the three files.

**Gate:** ORCH.

---

## G3 — Reading, tools and the first rules [P]

### T020 — [P] FFmpeg's output as bytes

**Files:** `src/assembly/ffmpeg.ts`; new `tests/unit/ffmpeg-data.test.ts`. **Proves:** plan 3.6 (`onData`). **Text:** plan 3.6 first part, 6.

**Test first.** With a real short Node child (`process.execPath`): every byte arrives in order, bytes above 127 included; `ToolEnd.stdout` is empty; stderr and the exit code are as today. With the fake launch: each chunk starts the 60 s limit again, a child without output is ended by it, a stop ends it, and an error thrown in `onData` ends the child and is the job's error. Without `onData`
the job's calls are today's. `assembly-ffmpeg.test.ts` is unchanged and green.

**Implement** as plan 3.6. This file stays the only one that starts a program for the assembly. **Gate:** ORCH.

### T021 — [P] What is wrong with a video, as a list

**Files:** `src/assembly/check.ts`; new `tests/unit/inspect-video.test.ts`. **Proves:** FR-011 (source), C6. **Text:** plan 3.6 second part.

**Test first.** One case per `part`: a wrong codec, size, rate, length and channel layout give `streams`; a missing, moved and renamed chapter `chapters`; a decoder message and a wrong number of frames `decode`; two faults give two entries. An ffprobe that ends with 1: `'throw'` rejects with `tool_failed` as today, `'fault'` gives one `streams`. A tool that does not start,
stalls or is stopped rejects in both. `checkVideo` throws, for each of these cases, the same text as at the phase base: the expected texts are literals made by running the unchanged function first; quote that run. Phase 22's option for a file without an edit list works on both.

**Implement.** The body becomes `inspectVideo`; `checkVideo` calls it. `assembly-check.test.ts` is unchanged and green. **Gate:** ORCH.

### T022 — [P] Loudness and peak of the finished sound

**Files:** `src/assembly/audio.ts`; new `tests/unit/finished-sound.test.ts`. **Proves:** FR-012, FR-013 (source). **Text:** plan 3.6 third part.

**Test first.** The one started command: `-protocol_whitelist file`, `-f mov`, the video's path relative to `quality/.work`, no picture, `aresample=192000` before `loudnorm`; its answer read as `{ lufs, peakDb }`; `-inf` gives `null`; an answer that cannot be read is `tool_failed`. The commands of the existing renders are unchanged (`assembly-loudness.test.ts`, `assembly-render.test.ts` untouched).

**Implement** `measureFinishedSound` around the private `measure`. **Gate:** ORCH.

### T023 — [P] FFT and band levels

**Files:** `src/assembly/fft.ts`, `src/quality/spectrum.ts`; `src/assembly/strip.ts` (only to import the moved function); new `tests/unit/{fft,quality-spectrum}.test.ts`. **Proves:** FR-026. **Text:** plan 3.3, R2, C2, spec FR-026.

**Test first.**
- `fft.test.ts`: against a direct DFT for sizes 8 and 64; forward and inverse give the input back within 1e-9 at 2^18; a size that is no power of two is an error.
- `quality-spectrum.test.ts`: `BAND_CENTRES_HZ` has 29 entries from 25 Hz to 16 kHz; a tone at each centre has its largest level in that band; +6 dB everywhere gives 6.00 within 0.01, in tone and course; two silent sides give 0; a difference signal 45 dB under the loudest is not used, however much it changes; a band that is silent on one side counts as 40 dB under the loudest one and gives a finite
  number; a mono WAV gives left = right and an unused difference; a sound that only gets wider has its tone difference in `difference`; windows with both sides at or below -60 dBFS are left out of the course and of `soundMs`; a span longer than 2 s is cut into blocks and an equal tone of 1.9 s and 5 s has the same levels within 0.1 dB.

**Implement** as plan 3.3. If `strip.ts` has an FFT of the shape `fft(re, im, inverse)` (`start.md`), it is moved to `fft.ts` unchanged and `strip.ts` imports it; its tests stay green and unchanged. Else `strip.ts` is not touched and the file is written beside it. No package. **Gate:** ORCH.

### T024 — [P] Facts of a project

**Files:** `src/quality/facts.ts`; new `tests/unit/quality-facts.test.ts`. **Needs:** T015. **Proves:** FR-022 (source), FR-024, FR-049 (reading). **Text:** plan 3.2, PD3; spec FR-035; `start.md`.

**Test first.** On a project of `buildFinishedProject` with a hold inside a ramp:
- notes: channel, number, velocity, start and end in samples of the WAV, `take.wavStartSample` taken off; changes: path, kind, `from` out of the log's `before.value`, `to`, `restsAt`, start and end; `clears` with their action;
- `videoMsAt` before, inside and after a hold, and at the segment's ends, against the assembly's pieces, at 30 and 60 fps, with an opening title;
- `voices` equal `voiceIntervals` of the fit; `reviewItems` equal the validation report's, item by item, with the narration's text;
- `fingerprint`: unchanged for a second read; another one after a change of only `featureIds`, title, start, narration text or (Phase 23) a shot of this segment; the other segments keep theirs;
- a `completed` log with a `null` sample, and a log, validation report or capture record of another version, are refusals that name the file and the command;
- what Phases 23, 25 and 20 add, one case each when `start.md` has it: the shots and the element areas; pedal, wheel and automation movements, with notes that a pedal lengthens ending at `soundsUntilMs`; plays with input ID, hash, first frame and level.

**Implement** as plan 3.2. The resolver and the holds are called exactly as the engine calls them (`resolveSegment`, `applyHolds`), with the arguments of `start.md`. No WAV is read here: `audioFile` is a path. **Gate:** ORCH.

### T025 — [P] What is on, and what is left on

**Files:** `src/quality/leftovers.ts`; new `tests/unit/quality-leftovers.test.ts`. **Needs:** T015. **Proves:** SC-004; FR-019. **Text:** plan 3.5, PD8; spec FR-016 (b), FR-019; `specs/krate-demo/contracts/presentation-api.md`, the lines the spec names.

**Test first.** SC-004's 14 action lists as one table; the whole result of `leftoversOf` is compared, with element, action and cause. Also: a highlight whose `durationMs` ends after the segment's end is on; a highlight hidden by a tab change is gone, one in a collapsed panel is not; a tooltip does not close a popup; `open` on a panel expands it;
`after` of the last action equals the state read with the added closing action, for a tab, an expansion and a reset; `changesPicture` for a repeated `select_page`, a highlight with the same style and with another one; `leftOut` for `scroll_to` and for an action on a highlight whose `durationMs` ended 299 ms and 300 ms before (`LIMITS.settleMs`); an element that is not in the
index changes nothing and is in `unknown`; a segment without a presentation action gives an empty list.

**Implement** as plan 3.5. The walk's input is built as `semantic-host.ts` builds it. `src/validator/` does not change. **Gate:** ORCH.

### T026 — [P] The report, its text and its writing

**Files:** `src/quality/{report,text}.ts`; new `tests/unit/quality-report-build.test.ts`. **Needs:** T014. **Proves:** FR-006 to FR-010, FR-050 (rule); SC-007 (failed write). **Text:** plan 3.10, 3.14; spec DS7, FR-002, FR-022, FR-036.

**Test first.**
- `outcomeOf`: an error gives `not_clean`, also beside a required `not_done`; a required `not_done` without an error `incomplete`; a `not_done` that is not required, a warning and a review item leave `clean`.
- "required": every `CheckId` is required, except `visible_parameters` without a presentation schema, `repeat` and `regression`.
- "the same bytes for the same facts": two builds from shuffled findings, checks and segments give equal bytes; the order is errors first, then segment, time, rule, path; one line break at the end; levels rounded to 0.01 dB. Every built report is accepted by its schema.
- Text: the header with outcome and numbers; a finding in the layout of `render-text.ts` with segment and `m:ss.s`; "Not checked" with reason and "required" or "not required"; the left-out items with their reason; "Demonstrated features"; "For the reviewer" with the sentence that the application does not judge them; the last line of FR-002 for the three outcomes. A title with a line break and a control
  character makes no new line (`cleanText`). The regression text ends with the sentence that names `krate-demo catalog-diff`.
- `writeReports`, each step failing through the seam: writing the previous report, writing the new one, recording it, writing the regression report, recording it. After each the files, the previous report and the manifest are byte for byte the old ones, a file that was not there is not there, and the error is `write_failed`. When only the regression step fails, the new quality report stays recorded and
  `current`. A file that cannot be put back is named in the message.

**Implement** as plan 3.10. `writeReports` uses T014's function and `PM.record`. **Gate:** ORCH.

### T027 — [P] The question the gate asks

**Files:** `src/quality/gate.ts`; new `tests/unit/quality-gate-rules.test.ts`. **Needs:** T011. **Proves:** FR-039 (order and text), FR-041; SC-011 (rules). **Text:** plan 3.12 `gate.ts`, PD11.

**Test first.** On small folders with a report file and planted `ArtifactStatus` lines: `null` for a current clean report, also one with warnings, with `repeat` and `regression` not done, and with `visible_parameters` not done and not required; a refusal for: none, missing, modified, stale by an input, stale by a setting, another version, other bars (the names are said), `not_clean` (errors by rule and segment),
`incomplete` (checks with their reasons). A report that has several of these faults gets the first in that order. The last line is `Run: krate-demo check <projectDir>`; without a finished default video the three commands stand in their order. Nothing is written (`listTree` before and after). The function takes neither options nor environment nor configuration: its three parameters are those of the plan.

**Implement** as plan 3.12, on `readQualityReport`. Nothing calls it before T052. **Gate:** ORCH.

### T028 — [P] `lane-common.mjs`

**Files:** new `EV/lane-common.mjs`, `EV/lane-common.test.mjs`. **Text:** plan 10, first two paragraphs.

**Test first.** Its own `RECORDS_DIR`, `SCRATCH_DIR` = `F:/tmp/krate-demo-phase26` (with a seam, so that the tests use a temporary folder); the names re-exported from `P16/lane-common.mjs` are the same functions; `runChild` puts `TEMP` and `TMP` into this phase's folder, passes an exit code on, redacts the user's folders and ends a child after its guard time (a real short Node child); `runApp` starts the
application's `main.ts` with the arguments as a list; `phaseBase()` reads exactly one heading of `start.md` and refuses none or two; `copyProject(from, to)` leaves the source with the same `listing`.

**Implement.** Re-export by name: `checkList`, `loadApp`, `sha256File`, `writeJson`, `readVersioned`, `redactor`, `buildProblems`, `hostProcesses`, `checkInstallsOff`, `listing`, `compareListings`, `seedProblem`. Nothing is copied from there, and Phase 16's file is not changed. **Gate:** EVID.

---

## G4 — The checks, the lanes and the command's tests [P]

### T030 — [P] The difference that is heard

**Files:** `src/quality/difference.ts`; new `tests/unit/quality-difference.test.ts`. **Needs:** T015, T023. **Proves:** SC-002, SC-003; FR-023, FR-025, FR-027 to FR-030, FR-050. **Text:** plan 3.4, 1.1, R1, R3, R4, R8, PD4, PD5; the full text of SC-002 and SC-003 in `spec.md` with R3's sentence.

**Test first.** Generated WAVs and plain facts, no project.
- "a change without effect" (SC-002): the seven verdicts, each number within 0.05 dB of the planted one; the case with 1.0 dB of own variation three times, with baseline notes at 0, 0, 1, 1 dB, 0, 1, 0, 1 dB and 0, 1, 1, 0 dB, always `own_variation_too_large`; its text holds tone, course and both own variations and not "no measurable difference". The first two verdicts with and without `featureIds` give the two rules; a
  feature without a change gives `no_change`.
- "never a false heard" (SC-003): the six reasons; the four rows of the fading note within 0.1 dB; the steady note `no_difference`.
- Passages and groups: changes that overlap, that start 499 ms and 500 ms after the other's end; a sweep's own time as the changed passage; the content's ends. R1: two equal onsets over different held notes are no pair. R4: a `clears` of the group's own action does not count, one of another action does. The order of the reasons, with a case that has two of them.
- 499 ms and 500 ms of compared sound; exactly 1.0 dB; exactly twice the own variation; an unknown own variation is `null` and is said in the text.
- `judgeFeatures`: `measurable` wins over the others; `no_difference` over `not_measured`; the reasons without doubles; `not_in_snapshot` (required, no other reason). `differenceFindings`: the places of plan 3.4's table; a group without a difference that belongs to a named feature with that finding gives no second one; the texts name segment, parameters and the fix, and none says that a listener
  cannot hear it.

**Implement** as plan 3.4, steps 1 to 7. Every bar comes from `BARS`. **Gate:** ORCH.

### T031 — [P] The rules for the sound

**Files:** `src/quality/sound.ts`; new `tests/unit/quality-sound.test.ts`. **Needs:** T015, T023, T024. **Proves:** FR-012 to FR-014, FR-018. **Text:** plan 3.7, PD14; corrections 6 and 7; spec FR-012 to FR-014, FR-018.

**Test first.** Each rule with a fault, a twin and one value just inside its bar, on both sides where there are two: peak above and at `truePeakDbtp`; a recording at 1 and just below; a voice with 3 and 2 neighbouring samples at 32766/32768, 3 just below it, 3 that are spread over two channels; loudness 0.9, 1.1, 2.9 and 3.1 LU away, both directions; `-inf` with notes or a voice (error) and
without both (nothing to judge); a segment that is heard only under the voice (the recording decides), not heard in either, without notes, without notes and voice; 5.0 s and 5.05 s of silence, silence across two segments, silence on the cards; dropped frames at 0, 1, the bar and above it, doubled frames. Every finding that has a time names it in the finished video.
`recordingLevels`: 29 bands per signal, -200 for an empty band, rounded to 0.01 dB; `heard` only from windows during notes.

**Implement** as plan 3.7. **Gate:** ORCH.

### T032 — [P] Place of the sound, and captions

**Files:** `src/quality/alignment.ts`; new `tests/unit/quality-alignment.test.ts`. **Needs:** T015, T023, T024. **Proves:** FR-020, FR-021. **Text:** plan 3.8, 1.1, C9, PD6; spec FR-020, FR-021.

**Test first.**
- `findPlace`: shifts of -4800, -1, 0, 1 and 4800 samples are found exactly, also with a second sound 12 dB louder on top; one stretch per second; a part shorter than 3 s is one stretch, one shorter than 1 s none; an empty stretch has the correlation 0 and no `NaN` anywhere; a repeating tone and a long steady one are not clear; `pause` is awaited before every stretch, and a `pause` that rejects ends the search.
- `decidePlace`: the clear stretch with the highest ratio, also when another has a higher correlation; correlation 0.149 and ratio 1.49 are not clear; none clear gives `null`.
- `judgePlaces`: exactly one frame is good, one sample more is `sound_out_of_place` with its cause, segment, time and shift in ms; no clear stretch is `not_done` with a message that names the segment and the fix (a note with a clear start); a segment without notes and a project without a voice have the count 0. A hold cuts the plugin's sound into parts that are searched apart.
- `judgeCaptions`: (a) to (e) of FR-021, each with a twin and an edge exactly at its bar; a narration without a voice is not judged.

**Implement** as plan 3.8, with `pluginBlock` and `BARS`. Nothing here reads a file. **Gate:** ORCH.

### T033 — [P] The rules for the picture

**Files:** `src/quality/picture.ts`; new `tests/unit/quality-picture.test.ts`. **Needs:** T015, T024, T025. **Proves:** FR-015 to FR-017, FR-050 (elements). **Text:** plan 3.9, 7.3 rows "011 to 015" and "016", C5, R5, PD7; spec FR-015 to FR-017.

**Test first.** Small grey frames made in the test, no FFmpeg, no project.
- "what is watched", over `followSegment` and `expectedChanges`: **one row per action kind** of plan 7.3 row 016, once where the state turns over (watched, with its frames) and once where it does not; **one row per reason** `scroll_to`, `highlight_may_still_show`, `no_reference_frame`: listed, the check still `done`. Parameters: moves of 0.09 and 0.10; a stepped one by one step; an element that is hidden;
  no presentation schema: `not_done`, not required; a related element that is not in the index: `not_done`, required, and the others are still watched.
- "seen or frozen": an immediate change that shows one frame early, one that shows 500 ms after its end and one a frame later; a ramp seen before its end but not after it is frozen, seen 400 ms after its end is not; a sweep that comes back, drawn and frozen; 63 and 64 pixels, 8 and 9 steps. The reference frame: more than one period of the slower rate before the change, inside the segment.
- "black and still": a black window in a grey frame, 98 % and just under, 100 ms and one frame less; a canvas of the colour `BACKGROUND` is not black; a moving element of 64 pixels is movement, one of 63 is not, also one that moves slowly all the time; 10 s and one frame more; a hold counts as still time; cards before and after are cut off; an area whose place or `view` changes starts a new still time.
- `FrameWatcher` keeps a copy of a reference frame, although the reader uses its array again, and drops it when its last watch closes (seen through a counter the test reads).
- `judgePicture`: the findings with cause, path, segment and time.

**Implement** as plan 3.9. `areaAt` comes from `picture-area.ts`, which this task does not edit. **Gate:** ORCH.

### T034 — [P] The two decoding commands

**Files:** `src/quality/tools.ts`; new `tests/unit/quality-tools.test.ts`. **Needs:** T015, T020. **Proves:** FR-004 (programs). **Text:** plan 3.6 table and bullets, 6; PD1, PD2.

**Test first.** The two argument lists word for word, with the crop out of the assembly and nothing from the demo file; the sound file is read as float samples and deleted from the work folder; frames are cut right when the chunks end inside a frame, at its end, or hold several; the array is the same object for each frame; the number of frames is returned; a last frame that is not whole, a failed tool, a
stop and a throwing `onFrame` end the job with the right code; the two commands never run at once.

**Implement** as plan 3.6. No frame is written to the disk. **Gate:** ORCH.

### T035 — [P] The rules for two projects

**Files:** `src/quality/compare.ts`; new `tests/unit/quality-compare-rules.test.ts`. **Needs:** T015, T023. **Proves:** FR-031 to FR-037 (rules). **Text:** plan 3.13; spec FR-031 to FR-037.

**Test first.**
- `comparisonOf`: repeat; regression; refused with its own reason for another plugin ID, another demo file on the same bundle, another run configuration, another snapshot on the same bundle.
- `compareRecordings`: noise at -90 and -70 dB relative to the segment within 1 dB, the worse channel counts; equal samples give `null`; both sides below -60 dBFS have nothing to compare, one side below differs; different lengths give the difference and are compared over the common content; other starts of the content are aligned.
- `buildRegression`: both hashes, versions and bundles; `onlyEarlier`, `onlyLater`, `changedInDemoFile` (a fingerprint that differs); per segment the change of length, level and tone, the tone equal to `toneDifferenceDb` over the stored sets; per change both measurements; new and gone findings, matched by rule, cause, segment and path inside the segment; the order: new errors, new warnings, changes that were
  `measurable`, then the rest in the demo file's order; no `outcome`. The result is accepted by its schema.
- `keepsPrevious(report in the project, own version)`: the four rows of the table in plan 3.13.

**Implement** as plan 3.13. Pure: no file, no project. **Gate:** ORCH.

### T036 — [P] Every cause has a fixture (red)

**Files:** new `tests/unit/quality-causes.test.ts`. **Needs:** T015. **Turned green by:** T050, T051 (`runs_differ`). **Proves:** SC-001. **Text:** spec SC-001 with the tables of parts B, C and D; plan 7.2 row 001.

One table: per row of `CAUSES` a fault, its twin without it, and for each bar of that row one case just inside. Each runs `checkCommand` with the fakes on a project of `buildFinishedProject`. Assertions: exactly one finding, with this rule, cause, severity and place; the twin none. "The keys of the table equal `CAUSES`": 0 missing, 0 more; this case is green from the start.
- `picture_black`: only the plugin's picture is black, the frame keeps the colour `BACKGROUND`. Just inside, among the others: a recording that peaks right below 1; a voice with two neighbouring samples at 32766/32768, and one with three right below it; a caption edge exactly one frame away.
- Without a finding: an immediate change that shows one frame early; a sweep of two half cycles that is drawn. The same sweep frozen gives `picture_frozen`.
- FR-021 (a) needs a fit that no real layout makes, so its row uses the importer seam `createNarration`. Rows of DS12 use `replaceArtifact` and say so in a comment.
- `runs_differ` uses `--against`, one row per cause.

A row that needs a member the helpers lack is written with a file-local function, not by editing a helper. **Gate:** ORCH (red as the table "Expected reds" says).

### T037 — [P] Refusals, and nothing else started or written (red)

**Files:** new `tests/unit/{quality-refusals,quality-command}.test.ts`. **Needs:** T015. **Turned green by:** T050. **Proves:** SC-006, SC-007; FR-002 to FR-004, FR-010. **Text:** plan 2.1, 3.11, 3.14, 7.2 rows 006 and 007, R9.

- `quality-refusals.test.ts`, one row per cause of FR-003: missing, modified and stale each of video, recording, log, narration track, captions and validation report; a log with the outcome `failed` whose files are all there and `current`; an `aborted` one; changed render settings; a demo file that changed; a log, capture record and validation report of another version; FFmpeg missing; and a held lock. Exit code, the
  repairing command in the text, `listTree` equal before and after, and for every exit 1 the last line starts with `not checked:`; exit 2 and 6 have no such line. One project with a stale recording **and** a stale narration track gets both in one answer.
- `quality-command.test.ts`: the codes 0, 1, 2, 4, 5 and 6 with the four last lines. "Only FFmpeg, only `quality/`": every started program is `ffmpeg` or `ffprobe`, one at a time; every path written through the seam lies in `quality/`, or is the manifest or the lock; `quality/.work` and the lock are gone at every end. "The old report stays", byte for byte, with the previous one and the manifest: a stop during a
  tool; **a stop through `io.signals` during the arithmetic, while no tool runs** (exit 5); a failed tool (exit 4); a failed write and a failed record at each step of plan 3.10 (exit 4). Existing files of `render/` and `media/` are unchanged after every case.
- A broken file (`video_broken`): every check that needs the file is `not_done` with the reason `video_broken`, the later tools are not started, the outcome is `not_clean`.

**Gate:** ORCH (red as the table says).

### T038 — [P] What the report says (red)

**Files:** new `tests/unit/quality-report.test.ts`. **Needs:** T015. **Turned green by:** T050. **Proves:** SC-005, SC-013 (measurements, paths), SC-025; FR-006, FR-008, FR-009, FR-050. **Text:** plan 7.2 rows 005, 013 and 025, 7.3 rows 006 to 010.

- "review items": a file with 2 flags and 1 narration segment without a reference; the list equals the validation report's, item by item; the outcome stays `clean`.
- "what was not done is said": the three projects of SC-025, each in the JSON file, the text, the outcome and the exit code; the clear match shifted by two frames gives `sound_out_of_place`, not `not_done`. Every report made without `--against` lists `repeat` as `not_done` with the sentence how to do it, and stays `clean`.
- "one case per reason of `not_done`": each required one gives `incomplete`; each that is not required does not.
- "every measurement": the clean report of a project with notes, voices, changes and holds has every member of parts B and C, the plugin level and four sets of 29 bands per segment, and none of them is `null`.
- "the same bytes": two checks of one project write byte-equal files, because the fakes give the same samples.
- "no path of the machine": no report and no text of this file's cases holds a drive letter, a back slash, the temporary folder or the user's name.
- "every rule ID is new": `CAUSES` against the validator's registry (green from the start).

**Gate:** ORCH (red as the table says).

### T039 — [P] Two runs and two versions (red)

**Files:** new `tests/unit/quality-compare.test.ts`. **Needs:** T015. **Turned green by:** T051. **Proves:** SC-009, SC-010; FR-031 to FR-037. **Text:** spec SC-009, SC-010; plan 3.13, 7.2 rows 009 and 010.

- "two runs": the five cases of SC-009; -70 dB within 1 dB; the pointer of the log's difference; outcome `clean` and exit 0 in the `runs_differ` cases; the videos' frames and chapters as a case of their own; the other folder's `listTree` before and after.
- "refused comparisons": a live lock in the other project, exit 6. Exit 1 with the reason: another plugin ID; another bundle with no quality report there, and with a stale one, both naming `krate-demo check <other>`; a log there with the outcome `failed`; a log, validation report or capture record there of another version; a folder that does not exist; the project itself, given in another letter case, with a back
  slash at the end, and through a junction. Both folders are unchanged in every case.
- "two versions": the four steps of SC-010 in one case after the other on one project, with the previous report byte for byte; the text names `catalog-diff`; `check` ends with 1 for the project's own error and not because of the comparison. The two kinds of old report (another version, other bars), as the previous report and with `--against`: no regression report, `regression` `not_done`, not required, with that reason, nothing refused.
  Tone from the stored sets after the recordings are deleted. A segment with only another `featureIds`, and one with only another narration text, are in `changedInDemoFile`; a segment that one side lacks is in `onlyEarlier` or `onlyLater`.

**Gate:** ORCH (red as the table says).

### T040 — [P] The publishing gate (red)

**Files:** new `tests/unit/quality-gate.test.ts`. **Needs:** T015. **Turned green by:** T050 and T052. **Proves:** SC-011; FR-038 to FR-044. **Text:** spec SC-011; plan 3.12, 7.2 row 011.

With a test preset in a temporary publishing folder, through Phase 22's seam for that folder (`start.md` names it):
- the six refusals of SC-011: exit 1, 0 started tools, an unchanged folder, the cause and `krate-demo check` in the text; the same preset without the member exports in all six;
- the two reports that export: a clean one with warnings whose only `not_done` checks are the two comparisons, and one without a presentation schema;
- order: an unfinished project gets `export`'s own message; a preset that also breaks its own length bar gets the gate's message first; a project without a default video gets the three commands;
- the list for an unknown ID marks the test preset, and only it; none of the five shipped presets has the member;
- "no way round": `EXPORT_OPTIONS` equals exactly the set of `start.md`; with a `not_clean` report the refusal is the same with every member of `render-configuration.json` set (exported and checked with them); a `Proxy` around `io.env` records the same names read with and without `requireCleanReport`;
- a preset with its own loudness or canvas does not make the report stale (PD11).

**Gate:** ORCH (red as the table says).

### T041 — [P] Lane B26, the build

**Files:** new `EV/lane-b26.mjs`, `EV/lane-b26.test.mjs`. **Needs:** T028. **Proves:** needed by SC-020 and SC-021. **Text:** plan 10 row B26 and its bullet; model `P16/lane-b16-build.mjs`.

**Test first,** with a fake child runner and a planted tree: an install switch that is ON or missing ends with 2 and 0 started programs; a usable build (built from this tree by `buildProblems`, with another `bundleSha256` than the reference record's) is kept and nothing is built; no build, one of another tree or one with the reference's hash starts exactly one build of Profundum and the host with
`-m:2 /nr:false` in Phase 16's phase tree; a new build with the reference's hash ends with 2 and says so; a host process that has the plugin loaded is named and ends with 2; the reference's hash comes from the `result.json` given as the argument, not from the script.

**Implement.** Record `records/lane-b26/result.json`: commit, tree, bundle hash, reference hash, built or kept, warnings. **Never run by an agent.** Notes: "deferred to the main loop at close: run `node specs/krate-demo-phase26/evidence/lane-b26.mjs <reference result.json>`". **Gate:** EVID.

### T042 — [P] Lane U26, the user's four answers

**Files:** new `EV/lane-u26.mjs`, `EV/lane-u26.test.mjs`. **Needs:** T028. **Proves:** SC-023 (rules). **Text:** spec lane U26; plan 10 row U26.

**Test first.** Without `--answers` it prints the four questions of the spec and ends with 2, nothing written; three or five answers, a word that is not `yes` or `no`, and no note are 2; four times `yes` is 0; one `no` is 1 and names the question; without R26's `result.json` it is 2; the record holds the questions, the answers, the note, the date and the SHA-256 of R26's `quality-report.json`, and is not
overwritten without `--again`; a note with a path of a user folder is refused.

**Implement.** Record `records/lane-u26/record.json`. The answers are the user's own words; no agent and no task gives them. **Gate:** EVID.

### T043 — [P] Lane R26 (and S26), the reference check

**Files:** new `EV/lane-r26.mjs`, `EV/lane-r26.test.mjs`, `EV/reference-profundum.json`. **Needs:** T015, T028. **Proves:** SC-018, SC-019, SC-022 (rules). **Text:** plan 10 rows R26 and S26 with the bullets "R26" and "reference-profundum.json", 1.1; spec SC-018, SC-019, SC-022.

**Test first,** on small generated projects in a temporary folder, with the command runner as a seam:
- the kept project's `listing` is the same before and after, at a pass, a failure and a stop; a project of another plugin ID, an unfinished one and a data file of another version end with 2 and 0 started programs;
- `export` runs only when the copy's video is not current, then `check`; the checked copy stays as `lane-r26/checked` in the scratch folder;
- the comparison of verdicts: 6 of 6 as the data file says is a pass; another verdict, a seventh group, a missing one, a `not_done` check other than the two comparisons, and an exit code that does not fit each fail with their name; a data file whose groups have **no** expected verdict (Seraphis) only lists them, with the number of `not_measured` ones and their reasons;
- the planted fault: only the sound after the named change is replaced, by that of the matched notes before it, sample for sample at the right places (seen on a generated WAV with two different tones); the log's hash is corrected and both are recorded again; the pass conditions of SC-019 one by one, each shown to fail;
- the printed table puts the measured numbers next to those of plan 1.1.

**Implement.** The data file: `schemaVersion` 1, `pluginId`, `expected` (the six rows of SC-018), `features` (both), `planted`. The lane's name in the record folder comes from the data file: `records/lane-r26/` or `records/lane-s26/`. `reference-seraphis.json` is **not** written now: its content comes from Phase 18's finished project. **Never run by an agent.** Notes:
"deferred to the main loop at close: run `node specs/krate-demo-phase26/evidence/lane-r26.mjs specs/krate-demo-phase26/evidence/reference-profundum.json <project>`". **Gate:** EVID.

### T044 — [P] Lane D26, two real runs

**Files:** new `EV/lane-d26.mjs`, `EV/lane-d26.test.mjs`. **Needs:** T028. **Proves:** SC-020, SC-021 (rules). **Text:** plan 10 row D26 and its bullet, 6 "Network"; spec lane D26.

**Test first,** with a fake runner that records every start:
- one case for each precondition, exit 2 and **0 started programs**: the bundle has the reference's hash; `lane-r26/checked` is missing; `seedProblem` of the checked copy's `run-configuration.json` is not null (its editor would look for an update on the network); the project's `plugin.module` is not the phase tree's bundle by path; no FFmpeg; B26's record is missing;
- the order: one prepared copy with `metadata` and `validate`, a second copy of it, then `run` and `export` in each, one after the other, then `check --against` the second run, then `check --against` the checked copy; a failed step ends the lane with 1, its name and the step's last lines;
- the judgement on planted reports: no `runs_differ` and a null depth for every segment (SC-020); both bundles named and different, and every segment held (SC-021); each condition shown to fail;
- both logs are copied to the records; no video, sound or voice file is; no path of the machine is in a record.

**Implement.** Records as plan 10 lists them. The host, the redirection of its settings and the recorder are started by `run` alone. **Never run by an agent.** Notes: "deferred to the main loop at close: run `node specs/krate-demo-phase26/evidence/lane-d26.mjs <project>`". **Gate:** EVID.

---

## G5 — The commands (sequential)

All modules are there. These three tasks put them together; every red of G4 becomes green.

### T050 — `krate-demo check <projectDir>`

**Files:** `src/cli/check.ts`; and only where a red shows a defect of the module itself: `src/quality/{facts,leftovers,difference,sound,alignment,picture,tools,report,text}.ts` with the unit test that pins it. **Red cases:** T036 (without `runs_differ`), T037, T038, the cases of T040 that only need a report. **Proves:** SC-001, SC-005, SC-006, SC-007, SC-025.
**Text:** plan 2.1, 3.11, 3.14; spec FR-002 to FR-004.

**Implement** the order of plan 2.1 without steps 5 and 9:
- `unfinishedLines` with its four parts in that order, the log's outcome among them; the check of the outcome is here only, so `export` and `preview` do not change.
- Tools one at a time; each later one is skipped when the file is broken. The plugin recordings and voices are read one at a time and dropped.
- `pause()` between segments, before every stretch and once more right before the writing.
- `regression` and `repeat` are `not_done`, not required, with the sentences of FR-033 and FR-034.
- The last line `not checked: the lines above say why` for every exit 1 without a report.
- The exit code follows from `outcomeOf` alone.

The red cases of T036 to T038 are not edited; a case that is wrong against the spec is corrected and put into the notes with the row it contradicts. **Gate:** with T052 (one gate for the group).

### T051 — `--against`, the previous report, the regression report

**Files:** `src/cli/check.ts`, `src/quality/{compare,report,text}.ts` with their unit tests where a red shows a defect. **Needs:** T050. **Red cases:** T039, the rows `runs_differ` of T036. **Proves:** SC-009, SC-010. **Text:** plan 2.1 steps 1, 5, 9 and 10, 3.13; spec FR-031 to FR-036.

**Implement.**
- Both folders are compared by `fs.realpathSync.native`; `--against` with the project itself or without a folder there ends with 1 before the lock.
- The other project: `readLockState` only (exit 6), then `unfinishedLines` with its own path in the text, then the comparison's kind. Nothing is written there: no lock, no file, no manifest entry.
- The report in the project is read **before** the new one is written; the table of plan 3.13 decides whether it becomes `quality-report.previous.json`, byte for byte. Previous and new report go in one step.
- The earlier side: the other project's report for a regression, else the previous one when its plugin version is another. Another schema version or other bars: `regression` `not_done`, not required, with that reason, nothing refused; an older `regression-report.json` stays.
- The regression changes neither outcome nor exit code (FR-036).

**Gate:** with T052.

### T052 — `export --preset` asks for a clean report

**Files:** `src/cli/export-preset.ts`, `src/assembly/publishing.ts`. **Needs:** T050, T051. **Red cases:** T040. **Proves:** SC-011, SC-012; FR-038 to FR-044. **Text:** plan 3.12 "Called in P22's ...", PD11.

**Implement.**
- `PublishingPreset.requireCleanReport?: boolean`; absent and `false` are the same.
- `cleanReportRefusal` between step 5 (the refusals of `export`) and step 6 (the fit and `maxDurationMs`) of Phase 22's order: under the lock, before FFmpeg and before the first write. The settings for "stale" are the project's own, `effectiveSettings` of its configuration, never those with the preset laid over.
- The list for an unknown ID adds `(needs a clean quality report)` to the presets that set the member.
- No option, setting or variable skips it. No file in `publishing/` changes.

`assembly-default-unchanged.test.ts` and Phase 22's preset tests are unchanged and green (SC-012). No placeholder is left in `src/` (rule 16). **Gate:** ORCH for the whole group: no expected red.

---

## G6 — Guide, the phases built before, real files [P]

### T060 — [P] `GUIDE.md`

**Files:** `GUIDE.md`, `tests/unit/guide-doc.test.ts`. **Proves:** SC-013 (guide); FR-012 (last sentence), FR-046, FR-047. **Text:** plan 8.5 step 11; spec FR-047.

**Test first.** `guide-doc.test.ts`: the row for "Check the finished video" with **one required phrase for each of the eight points** of plan 8.5 step 11; the section's commands parse; the table of rules equals `CAUSES` (rule, cause, severity) and the table of bars equals `BARS` (name and number), both ways, with one planted wrong number, one missing row and one extra row that each fail; still ten steps, and
`check` is allowed in the list of commands; no plugin name. No assertion of the present cases is loosened.

**Implement.** Short sentences for a reader who never saw the code. Say: what "clean" does not say; that `check` has to be run **before** the plugin is updated; that another change in the same half second, or a meter that always moves, can hide a frozen picture; that a demonstration of long steady notes ends as `incomplete` and that a note with a clear start repairs it. **Gate:** ORCH.

### T061 — [P] Shots in the picture (Phase 23)

**Files:** `src/quality/{picture-area,picture}.ts`; new `tests/unit/quality-phase23.test.ts`. **Proves:** FR-049 (Phase 23). **Text:** the four rows "23" in plan 7.3; spec FR-049; `start.md`.

**Test first.**
- "compared at its place": a change under a placement that a strip makes smaller; frames before and after are compared only under the same placement and view; a box that is drawn over the picture is left out of the comparison.
- "black and still beside a strip": a black picture above a drawn strip gives `picture_black`; a strip that moves beside a still plugin gives `picture_still`; another place or view starts a new still time.
- "a shot in the way": a moving view, a resize and a "before" picture inside the window make a watch `not_done` when no change was found, and it is required; when the change is seen, it is `done`.
- "the element is outside the shot": a resting view counts for a parameter only when the snapshot's element areas say that the element lies inside it.
- `quality-picture.test.ts` is unchanged and green.

**Implement.** `pictureAreas` reads the assembly's pieces and shots by the types that `start.md` quotes, and the areas that T024 read. If Phase 23 is not in the tree: no test and no change; the notes say "does not apply" with the evidence of `start.md`, for `compliance.md`. **Gate:** ORCH.

### T062 — [P] Controllers and audio input (Phases 25 and 20)

**Files:** `src/quality/{difference,facts}.ts`, `tests/unit/quality-facts.test.ts` (added cases only); new `tests/unit/{quality-phase25,quality-phase20}.test.ts`. **Proves:** FR-029 (last sentence), FR-049 (Phases 25 and 20). **Text:** the rows "25" and "20" in plan 7.3; spec FR-049; `start.md`.

**Test first.**
- Phase 25: a group that also holds a pedal, wheel or automation movement is `not_measured` with `not_a_parameter_change`; a program change between the passages is `state_replaced`; a note that a pedal holds lasts to `soundsUntilMs` and counts as sounding at the next onset.
- Phase 20: two plays with the same input ID, hash, first frame and level are matched and measured; another level or first frame is `other_notes`; a log without times is `other_notes`; one long play over the change is **not** a held note.
- `quality-difference.test.ts` is unchanged and green.

**Implement** in `difference.ts`; `facts.ts` only if T024 left a member out. A phase that is not in the tree gets no test, and the notes say "does not apply" with the evidence. **Gate:** ORCH.

### T063 — [P] Faults in a real file (written, not run)

**Files:** new `tests/assembly-real/quality.test.ts`; new `tests/assembly-real/faults.ts` if the file would otherwise hide its cases. **Proves:** SC-015 to SC-017 (cases). **Text:** spec SC-015 to SC-017 with R5; plan 7.2 rows 015 to 017; correction 7.

Opt-in, off by default, in no gate. The task runs typecheck and eslint on it and starts no FFmpeg: T070 does. One generated project, exported once with the real tools through the commands, in the file's temporary folder.
- "faults in a real file": the ten faults of SC-015, one file at a time, made by FFmpeg from the export or from the generated recordings, the hash recorded again in the test. Black is drawn only inside the plugin's picture. Each gives its finding; every finding that has a time names it within 100 ms.
- The untouched export has no error; it holds the same sweep, drawn, and **one change that shows one frame early**. A small element of 12 x 12 pixels that moves for 11 s gives no `picture_still`.
- "the cards are not black". "The same twice": findings equal, levels within 0.01 dB, places within one frame.

**Gate:** ORCH (typecheck, lint).

---

## G7 — Real FFmpeg, red to green (sequential)

### T070 — `npm run test:assembly`

**Files:** new `EV/records/test-assembly.md`; fixes only in `src/quality/**`, `src/cli/check.ts`, the members that T020 to T022 added in `src/assembly/`, `tests/helpers/fake-ffmpeg.ts`, `tests/assembly-real/{quality.test,faults}.ts` (defects of a test only), and the unit test that pins a corrected argument. **Proves:** SC-015 to SC-017.

1. Nothing heavy runs beside it. First the new file alone, detached, output in a log of the task's scratch folder: `npx vitest run --config vitest.assembly.config.ts tests/assembly-real/quality.test.ts`. No tool call takes longer than 270 s.
2. Show that it can fail: three planted wrong values (a time off by 200 ms, a missing fault, a `picture_still` on the moving element), reverted afterwards.
3. A red is fixed at its cause. A fix that changes an argument or a formula first changes the unit test that pins it. A difference between the fake and the real FFmpeg is fixed in the fake too, with a case in `quality-helpers.test.ts`. Then only that file runs again. **No bar is moved.**
4. When it is green, one full `npm run test:assembly`, the files of Phases 15, 22 and 23 included: it proves that `checkVideo`, `runTool` and the measurements behave as before. When the single run shows that the whole takes more than about five minutes, it is deferred to the main loop with this command, and the record says so.
5. `test-assembly.md`: FFmpeg version, date, summary line, wall clock, and per fault the finding, its time and the planted time; the two runs of SC-017 side by side.

FFmpeg absent, or a result that only a changed bar could satisfy: **blocked**, with the numbers. **Gate:** ORCH.

---

## G8 — Integration (sequential, last group)

### T080 — Test-edit audit, repository lints, CI

**Files:** new `EV/test-edits.md`.

1. The table `| File | Removed lines | Reason |` with one row for each file below `apps/krate-demo/tests` and `contracts/**/*.test.mjs` that exists at the phase base and lost a line; the number is that of `git diff -U0 <phase base> -- <file>`. The reasons come from the tasks' notes and are checked against the diff. A row that stands for a dropped or loosened assertion is a finding, and the task returns
   `blocked`. `assembly-inputs`, `assembly-failures`, `assembly-check`, `assembly-ffmpeg`, `metadata-cli`, `package` and `assembly-default-unchanged.test.ts` have no row.
2. From the repository root, last line quoted: `node tools/lint-serial-test-runs.js`, `node tools/lint-test-scope.js`, `node tools/lint-tidy-scope.js`, `node tools/lint-gate-mirrors-ci.js`, `node tools/lint-demo-no-ai.js --root specs/krate-demo-phase26/evidence`. No C++ and no plugin changed, so `lint-odr.js` and the plugin lints are not reached.
3. No placeholder is left: no `not implemented yet (T` in `src/`.
4. **CI additions for this phase:** the contract glob of T010 is the only one that is needed; it is written, **not pushed**. Read the job `orchestrator-windows` and name the step that reaches each new test file: "vitest" for `tests/unit/quality-*`, `fft`, `ffmpeg-data`, `inspect-video`, `finished-sound`, `write-files`, `check-inputs`; "contract tests" for `contracts/quality/`; "no-ai check" and "plugin-names check"
   for `src/quality/`. Quote the steps. The path filter covers `apps/krate-demo/**`. If a step does not reach a new test, stop: only T010's line is inside the fence.

**Gate:** none of its own (the closing gate).

### T081 — `lanes.md` and PENDING-CI

**Files:** new `EV/lanes.md`. **Text:** plan 10; spec "Lanes that need the user or the main loop"; form: `P16/lanes.md`.

**First sentence of the file:** `node tools/clean-test-output.js --apply` must not run before D26 has passed. It empties `F:/tmp`, where the kept projects and the checked copy lie.

One table per lane, in the order R26, B26, D26, U26, S26, CI: SC IDs, why it is a lane, who runs it, **what the user does first**, the exact command from the repository root, what it runs, exit codes, the record file, pass, on a red, what restarts it.
- **R26** (SC-018, SC-019): the user names the folder of the kept Profundum project. `node specs/krate-demo-phase26/evidence/lane-r26.mjs specs/krate-demo-phase26/evidence/reference-profundum.json <project>` → `records/lane-r26/{result.json, quality-report.json, planted-report.json}`.
- **B26** (needed by SC-020, SC-021): nothing first, but every host that has Profundum loaded is closed. `node specs/krate-demo-phase26/evidence/lane-b26.mjs specs/krate-demo-phase16/evidence/records/lane-a16-profundum/result.json` → `records/lane-b26/result.json`. Both install switches are OFF.
- **D26** (SC-020, SC-021): the user leaves the desktop, mouse and keyboard alone, the screen unlocked, notifications off; nothing heavy runs. `node specs/krate-demo-phase26/evidence/lane-d26.mjs <project>` → `records/lane-d26/{result.json, repeat-report.json, regression-report.json, log-1.json, log-2.json}`. No voice files are asked for: they come with the copy.
- **U26** (SC-023): the user watches the reference video and reads its report; the four questions word for word. `node specs/krate-demo-phase26/evidence/lane-u26.mjs --answers yes,yes,yes,yes --note "<text>"`, with the user's own answers → `records/lane-u26/record.json`.
- **S26** (SC-022): **pending, not failed,** until Phase 18's lanes A18 and U18 have passed. Then the main loop writes `reference-seraphis.json` from that project (plugin ID, groups without expected verdicts, features, the change for the planted fault) and runs R26's command with it → `records/lane-s26/`.
- **`npm run test:assembly`:** agent-run, in no gate and not in CI; the main loop repeats it only when `src/quality/` or `src/assembly/` changed after T070, or when T070 deferred it.
- **Not needed:** pluginval, `tools/gen-screenshots.js`, clang-tidy, the CPU lane, an authoring trial, new voice files.
- **PENDING-CI:** SC-024. `demo-ci.yml` on the roadmap's one pull request into `main`, opened by the user: job `orchestrator-windows`, steps "vitest", "contract tests", "no-ai check" and "plugin-names check", for SC-001 to SC-014 and SC-025; job `native-windows` green without a change. The run's address goes into `compliance.md`. The path filter does not see a change that is only below `specs/`.

**Verify:** `node tools/lint-serial-test-runs.js` and `node tools/lint-test-scope.js` stay green. **Gate:** none of its own.

### T082 — Closing checks

**Files:** new `EV/records/closing.md`. No source change; a red is fixed by the closing gate's fixer in the file that owns it.

Run and quote the last line of each:
1. EVID, all scripts: `node --test "specs/krate-demo-phase26/evidence/*.test.mjs"`, 0 skipped.
2. `git diff --stat <phase base> -- plugins dsp apps/krate-demo/host apps/krate-demo/fixture-plugin apps/krate-demo/authoring apps/krate-demo/publishing apps/krate-demo/src/validator apps/krate-demo/package-lock.json` is empty. `git diff --name-only <phase base>` with the untracked files lies in the tasks' **Files** lines; the files that `start.md` names as changed before are named apart.
3. The stored `status` texts have the bytes of T002; `projects.ts` differs only by the option of T012.
4. `dependencies` and `devDependencies` are those of the phase base. The new files hold no user name, no machine name and no path of a user folder.
5. **For SC-026,** ready to be copied into `compliance.md`: the result of T001 for Phases 25, 22, 23, 19 and 20; for each rule of FR-049 the test's name, or "does not apply" with the evidence (T061, T062); the commit of Phase 22's code; the roadmap's row with Phase 22 for Phase 26.
6. **PENDING-CI:** SC-024, copied from `lanes.md`. **Deferred lanes, run by no agent:** R26, B26, D26, U26, S26, each with its command.
7. The agents' scratch folders below `F:/tmp/krate-demo-phase26/` are gone, each deleted by the task that made it. No other folder below `F:/tmp` was touched.

**Gate:** the closing gate. Expected reds: none.

---

## Notes for the comply step

- Until the lanes have run, SC-018 to SC-021 and SC-023 are `pending-lane`, SC-022 is pending on Phase 18, and SC-024 is `pending-ci`. The tests of the lane scripts prove the scripts' rules, not a lane's claim.
- SC-015 to SC-017 are read from `EV/records/test-assembly.md`. They run again only when `src/quality/` or `src/assembly/` changed after T070.
- **For the reviewer to judge:** correction 7. SC-015 asks for the time within 100 ms for each of its ten faults, but a wrong loudness and a cut-off file have no place in time. Their finding is asserted without one.
- SC-012 is Phase 22's own comparison (`assembly-default-unchanged.test.ts`), unchanged. It covers the default export and `preview` of the helpers' projects.
- SC-026 is the reviewer's own reading of `start.md`, `closing.md` and the roadmap's row.
- The bars and severities that are a choice (1.0 dB and twice the own variation, 5 s of silence, 10 s of still picture, 3 LU, 500 ms) stay proposals for the user's review, and so does the question of plan section 13, item 2: a demonstration of long steady notes can never be `clean`.
