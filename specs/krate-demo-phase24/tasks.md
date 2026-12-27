# Tasks: Krate Demo Phase 24, Graphical Project Editor and Partial Regeneration

**Spec:** `specs/krate-demo-phase24/spec.md` (DS1 to DS13, FR-001 to FR-066, SC-001 to SC-026).
**Plan:** `specs/krate-demo-phase24/plan.md` (0 corrections C1 to C10, 1.1 stack, 1.2 measurements, 3.1 to 3.11 modules, 4 contract, 5 dependencies, 6 errors, 7 safety, 8 build, 9 tests, 10 lanes, 11 order, 12 risks,
13 decisions PD1 to PD30).
**Roadmap:** `specs/Krate-demo-roadmap.md`, Phase 24.
**Date:** 2026-12-27. **Branch:** `feat/krate-demo`. HEAD at writing: `8a191dce9`.
**Status:** DRAFT task list. Nothing is implemented, built or run. **Platform:** Windows only.

**THE APPLICATION CONTAINS NO AI:** no model call, no speech service, no MCP server, no network call. A task that would add one is defective.

---

## How to read this file

- Groups run in order. A group marked **[P]** runs its tasks at the same time. Each of its tasks creates new files, or fills a placeholder of this phase, or edits one existing file that is no barrel, configuration, schema index, common test helper or workflow file. File lists are pairwise
  disjoint within a [P] group. This is the reading of [P] that Phases 12, 14 to 18, 22, 23 and 26 used.
- **Every edit of a shared file is in a sequential group:** both `package.json` files, tsconfigs, lint and test configurations, `.gitattributes`, `.gitignore`, the lints in `tools/`, `guard-ci-gates.js`, `demo-ci.yml`, the application's command modules, `workflow-chain.ts`: G2 and G9.
  T011 also writes **every module of `editor/src/` as a compiling placeholder with its final signature**, so later tasks touch only their own files.
- Each task is the executor's binding instruction. Where it names a section of `plan.md`, a PD or an SC row, **that text binds the task as if copied here**, as amended by "Corrections to the plan". Every clause of the SC row and of the plan's row in 9.2 that a task proves is an assertion.
- **Canonical order: failing test → implement → zero warnings → tests pass.** This phase has no probe task, so there is no exemption.
- Paths without a prefix are below `apps/krate-demo/`. `ED/` = `apps/krate-demo/editor/`. `EV/` = `specs/krate-demo-phase24/evidence/`. `P16/` = `specs/krate-demo-phase16/evidence/`, `P5/` = `specs/krate-demo-phase5/evidence/`.
- "Core", "page", "command process" are the words of plan 1. **"Later phases"** are Phases 19, 20, 22, 23, 25 and 26, which are built before this one.
- **Find code by its name, not by a line number.** The plan's line numbers are of `8a191dce9`. `EV/records/start.md` (T001) says what the later phases changed. Read it before every task.

### Preconditions the main loop meets before the build stage

1. Phases 25, 22, 23, 19, 20 and 26 are built and committed, in that order (DS11). `spec.md`, `plan.md` and this file are committed. `git status --porcelain -- apps/krate-demo tools .github` is empty.
2. **The build workflow's gate reaches the editor's package.** Today `ORCH_LANE` in `.claude/workflows/krate-demo-phase.js` runs only the scripts of `apps/krate-demo/package.json`, so the gate would never run a test of `ED/`. No task may change `.claude/`. The main loop adds this
   text at the end of `ORCH_LANE`'s command list, commits it, and T001 checks that it is there:

   ```
   then, once ${APP_DIR}/editor/package.json exists, in ${APP_DIR}/editor (the EDITOR lane):
     npm ci, only when node_modules is missing or older than package-lock.json (it downloads no browser program)
     npm run typecheck ; npm run lint ; npm run build ; npm test
     last, when everything else has ended and nothing runs beside it: npm run test:quiet, once ${APP_DIR}/editor/tests/quiet holds a *.test.ts
   Never npm run test:window (opt-in, a task runs it) and never the editor itself.
   ```
3. `apps/krate-demo/node_modules` and `apps/krate-demo/contracts/node_modules` exist. FFmpeg and a built host are needed only by the lanes.
4. No two phase workflows run in this working tree at the same time.

### Dispatch instructions (read before converting this file into groups)

- **`native_targets`:** `[]`. **`test_targets`:** `[]`. **`plugins_touched`:** `[]`. No `gate_prefix`, no `build_tree`. No C++, CMake or plugin file changes, and no C++ test executable is added, so there is no scan-root task and no clang-tidy target.
- **`parallel=true`:** G3, G4, G6, G7. **Sequential:** G1, G2, G5, G8, G9.
- **Gate per group:** G1: none. G2: ORCH, EDITOR and TOOLING. G3 to G8: ORCH and EDITOR. G9: the closing gate (ORCH, EDITOR, TOOLING; the native lane has no file of this phase).
- **No gate lane reaches files under `specs/`.** A task that writes an evidence script runs lane EVID on it and quotes the last lines. T093 runs all of them together.
- **Planned stops:** T001 (a later phase is missing; the workflow has no EDITOR lane; Electron 45 is no longer supported). Any task also stops (`blocked`) when it needs a frozen signature changed, a bar changed, an assertion dropped, a path outside rule 1, a plugin or C++ change, or a ruling that neither spec nor plan holds.

### Rules every task obeys (a task that breaks one is defective)

1. **Scope fence.** Only the paths of the tasks' **Files** lines change. **Never:** `plugins/`, `dsp/`, `host/`, `fixture-plugin/`, `patterns/`, `authoring/` (so no `FORMAT.md` and no example), every contract but the new `contracts/editor/`, `specs/krate-demo/contracts/`, `.claude/`, any `CLAUDE.md`,
   the application's `package-lock.json` and dependencies, its tsconfig and vitest configurations, `src/` except the five files of T014, any file of another phase's folder.
2. **Never the user's real setup.** Every test works in a new temporary folder and sets `KRATE_DEMO_EDITOR_DIR`, `TEMP`, `TMP`, `APPDATA`, `LOCALAPPDATA` and `ProgramData` to folders below it. No gate test opens a window, starts Electron, loads a plugin, starts the real host or FFmpeg, opens a socket, or reads a system
   VST3 folder, the user's settings, voice files or a kept project. The one case that starts `electron.exe` is in `ED/tests/window/`: opt-in, off by default, hidden window.
3. **Never a lane of the main loop or the user** ("Lanes" below). The task writes the script, tests its rules on planted input, and returns done with the note "deferred to the main loop at close: run `<script>`". The same for any measurement longer than about five minutes.
4. **Existing tests stay as they are.** Only `tests/unit/guide-doc.test.ts` gets a row. `tests/helpers/workflow-chain.ts` changes as T015 says. No assertion is dropped, loosened or skipped (SC-018).
5. **No name of a real plugin,** of its parameters, presets or elements in `ED/`, `contracts/editor/` or `GUIDE.md` (`ED/tests/` may read the committed fixtures and the trial of SC-007 by path). Under `EV/` real names are allowed.
6. **Meaning, not position.** No coordinate in a message, a setting or a state. Nothing sends input to a window or captures the screen, tests included.
7. **No total is pinned** that a later change of another phase moves (commands, options, action types, fixtures). A test reads the code's table or walks the folder. The only fixed floor is the number of fixtures that `start.md` counted.
8. **No bar is moved:** 1000 ms and 30 s stay; the reading on this machine must be at most 600 ms and 18 s.
9. **No second set of rules.** A state, a finding, a refusal or a printed line comes from the application's own function. The editor's code never repeats a rule of the validator, of `status` or of a command.
10. **No timer in the core,** and it never ends a process (PD23). The command process never calls `process.exit`.
11. **Foreign text is a text node.** `innerHTML` and its relatives, `title` attributes, `<select>`, `<datalist>`, `alert`, `confirm`, `prompt`, inline style or script and web storage are not used (plan 3.9).
12. **Red first.** Each new case is run before the implementation, and its red is quoted in the notes. Where the code is there already, the task shows the red with a planted wrong input and says so.
13. **What a [P] task may run,** from `ED/`: `npx tsc --noEmit -p <project>` (it judges only errors in its own files), `npx eslint --max-warnings 0 <own files>`, `npx vitest run <own tests>`; and EVID on its own scripts. It installs nothing and does not write `ED/dist/`. The full suites are the gate's work.
    A half-written file of another task is no finding. A defect in a file of another task goes into the notes; the gate's fixer repairs it.
14. **Evidence scripts:** ES modules for Node 24, built-ins only, nothing runs on import (`import.meta.main`), no stdin, no socket. Each exports its pure functions and `main(argv, seams)`. Exit 0 = passed; 1 = a check failed; 2 = usage or a missing precondition with nothing started. The last line is
    `<lane>: PASS <n>/<n> checks` or names the check. Tests: `fs.mkdtempSync`, that folder deleted by its full name, no wildcard.
15. **Private data.** No file holds a user name, a machine name or the path of a user folder. The voice files are AI-generated: a text says "the voice files" and names no person.
16. **Scratch** is a new folder of the task's own below `F:/tmp/krate-demo-phase24/`, deleted by its full name at the end. Never a wildcard, never a file of someone else.
17. **Zero warnings** in tsc, eslint and vitest; no suppression without a one-line reason. No commit, no push, no CI trigger: the main loop and the user do those.
18. A **placeholder** throws `new Error('not implemented yet (Tnnn)')`, has its final signature and passes tsc and eslint. No placeholder is left after G6.

### Lanes (referenced by every task)

- **ORCH** (orchestrator lane), from `apps/krate-demo`: `npm run typecheck`, `npm run lint`, `npm test`, `npm run test:contracts`, `npm run check:no-ai`, `npm run check:plugin-names`.
- **EDITOR,** part of the orchestrator lane, from `ED/`: `npm run typecheck`, `npm run lint`, `npm run build`, `npm test`; last and alone `npm run test:quiet` (from G7 on).
- **TOOLING:** `node --check` on each changed tool, `node tools/lint-demo-no-ai.js --self-test`, `node tools/lint-demo-plugin-names.js --self-test`, `npx --yes yaml@2.6.1 valid < .github/workflows/demo-ci.yml`, `node tools/lint-gate-mirrors-ci.js --self-test`, `node tools/lint-gate-mirrors-ci.js`,
  `node tools/lint-serial-test-runs.js`, `node tools/lint-test-scope.js`, `node tools/lint-tidy-scope.js`.
- **EVID,** run by the task itself from the repository root: `node --check <script>`, `node --test <its .test.mjs>`, `node tools/lint-demo-no-ai.js --root specs/krate-demo-phase24/evidence`.
- **WINDOW,** opt-in, agent-run in T080 only: `npm run test:window` in `ED/`.
- **NATIVE:** nothing in this phase.
- **Main loop or user only:** B24, E24, CI24. T092 registers them.

### Corrections to the plan made in this list (binding; every assertion of plan section 9 is kept)

1. **The order of plan 11 is regrouped by dependency.** Step 0 = G1; 1 = T010, T012, T013, T090; 2 = T011, T014, T015; 3 = T021, T040; 4 = T022; 5 = T023, T024; 6 = T026, T027; 7 = T020, T025, T044 to T048, G5, T060 to T063; 8 = T032, T049, T064 to T068, T070 to T075; 9 = T028 to T031, T041, T077, T080; 10 = T042, T076, T081;
   11 = T078; 12 = T034, T035, T043, T092; 13 = T091 to T093.
2. **The CI steps of the editor are written in the last group** (T090), not in step 1. The contract glob goes into `demo-ci.yml` in T012, because `lint-gate-mirrors-ci.js` compares it with the commit gate.
3. **`handle` answers as soon as a message is accepted.** The `Reply` does not wait for a question, a system dialog or the end of a command: the page sends one message at a time, so a late reply would hold back a stop. What a flow does after its first `await` on one of these runs through the guarded function of plan 3.8.
4. **The core is several files.** `core/editor.ts` holds `createEditor`, the order of checks and the table of messages that pass. New beside it: `core/context.ts` (what a flow may use), `core/demo-text.ts` (validation turn, `currentReport`, save, outside changes) and `core/flows/{open-project,unsaved,files,close,run,voice}.ts`.
   `WindowPort`, `EditorOptions` and `Editor` are declared in `context.ts` and exported again by `editor.ts`.
5. **`page/start.ts` is new:** it calls `mountPage(document, window.krateDemoEditor)`. `page.ts` itself does nothing on import, so that a test can load it. `krateDemoEditor` is the name `preload.cjs` gives the bridge.
6. **The names of `PAGE_FILES`** are `/index.html`, `/style.css`, `/page/<module>.js`, `/page/views/<view>.js` and `/shared/<module>.js`. `PAGE_URL` stays `app://editor/index.html`; its script is `./page/start.js`.
7. **The temporary folder of a voice import** is made below `env.TEMP` of `EditorOptions`, else `os.tmpdir()`. So a test can redirect it.
8. **`Chain` gets three members, not one** (T015): `run`, `installation` and `writeVoices`. An editor test needs the paths of the fake plugin, host and sidecar for its dialogs.
9. **Tests of single views and flows are in files of their own** (`view-*.test.ts`, `flow-*.test.ts`), so that G6 can run side by side. The files that plan 9.2 names stay and hold what the plan says.
10. **The downloaded Electron program** is needed only by T080, the lanes and the user. An agent's download goes to a cache folder in its scratch folder, through the environment variable `electron_config_cache` (https://github.com/electron/electron/blob/v45.8.2/docs/tutorial/installation.md).

### Expected reds, by gate

| After | Red and expected | Anything else red |
|---|---|---|
| G1 | no gate | |
| G2, G3 | none. No test calls a placeholder | a defect |
| G4 | the cases of T044 to T048 that call `createEditor`: they fail in the case itself, by `not implemented yet (T050)`, never as a load or type error | a defect |
| G5 | of the same files, each case that sends a message whose flow is a placeholder: its `Reply`, `notice` or first failed assertion names `not implemented yet (T060)` to `(T063)`. T050 and T051 list in their notes the cases that are green; those stay green | a defect |
| G6 to G9 | none | a defect |

### Dependency overview

```
G1      T001 start check
G2      T010 package → T011 shared types, placeholders → T012 settings contract, lists → T013 both lints → T014 application exports → T015 chain helper
G3 [P]  T020 messages · T021 json-text · T022 forms, catalog fields · T023 command process · T024 command table, lines, runner · T025 files, settings, steps
        T026 inputs, states · T027 segment table · T028 window options, guards · T029 start · T030 launcher · T031 fake Electron · T032 dom, list control
        T033 bench · T034 lane-common · T035 path and start checks
G4 [P]  T040 working text (T021) · T041 shell, main, preload (T028, T029, T031) · T042 fake processes (T023) · T043 lanes B24, E24 (T034)
        red: T044 same state · T045 locks, one segment, repeat · T046 outside, leaving · T047 one at a time, quiet run · T048 settings, files, voice, report
        T049 action form (T022, T032)
G5      T050 the core's frame → T051 the demo text
G6 [P]  T060 files · T061 close · T062 run, repeat · T063 voice · T064 page, style · T065 plugin, author · T066 demo file · T067 run, voice, video · T068 segments
G7 [P]  T070 commands · T071 forms · T072 findings, suggestions · T073 segments, text · T074 keyboard · T075 sources · T076 quiet group · T077 hidden start · T078 GUIDE
G8      T080 hidden start, run → T081 quiet group, run
G9      T090 CI → T091 lints, audit → T092 lanes.md, PENDING-CI → T093 closing checks
        --- main loop: commit; B24 → (user) E24 → (user) CI24 ---
```

### SC → task map

| SC | Test or red case | Implemented by | Proven by |
|---|---|---|---|
| SC-001 | T044 | T014, T015, T023 to T027, G5, G6 | EDITOR |
| SC-002 | T024, T070 | T024, T064 to T068 | EDITOR |
| SC-003 | T045 | T050, T051, T062 | EDITOR |
| SC-004 | T045 | T062, T063 | EDITOR |
| SC-005 | T027, T045, T073 | T027, T062, T068 | EDITOR |
| SC-006 | T048, T071, T072 | T051, T066 | EDITOR |
| SC-007 | T076 | T051 | EDITOR (quiet), T081 |
| SC-008 | T022, T040, T071 | T021, T022, T040, T049, T066 | EDITOR |
| SC-009 | T046 | T051, T060 | EDITOR |
| SC-010 | T023, T076 | T023, T061, T062 | EDITOR (quiet), T081 |
| SC-011 | T047, T076 | T025, T050, T051 | EDITOR |
| SC-012 | T020, T028, T041, T047, T073, T075, T077 | T020, T028, T041, T050, T062 | EDITOR, WINDOW |
| SC-013 | T025, T048 | T025, T060 | EDITOR |
| SC-014 | T048 | T026, T060 | EDITOR |
| SC-015 | T013 | T013, every task | ORCH, EDITOR, TOOLING |
| SC-016 | T074 | T032, T064 to T068 | EDITOR; E24 |
| SC-017 | T030, T078 | T030, T078 | ORCH, EDITOR |
| SC-018 | T035 | every task | EVID (T093) |
| SC-019 | T043 (rules) | T043 | lane E24 (user) |
| SC-020 | none possible | T012, T090 | PENDING-CI |
| SC-021 | T010, T012 | T010, T012 | ORCH, EDITOR, TOOLING |
| SC-022 | T029, T047 | T029, T041, T050 | EDITOR, WINDOW |
| SC-023 | T046 | T050, T051, T061 | EDITOR |
| SC-024 | T022, T072 | T022, T032, T049 | EDITOR |
| SC-025 | T040 | T040 | EDITOR |
| SC-026 | T035 | T001 | EVID |

**FR → task.** FR-001: T010, T030, T078. FR-002: T028, T041, T077. FR-003: T020, T041. FR-004: T020, T075. FR-005: T013. FR-006: T032, T064, T074. FR-007: T032, T073. FR-008: T029, T047, T050. FR-010 to FR-012: T024, T065 to T068, T070. FR-013: T024, T064. FR-014: T044, T050. FR-015: T060, T065. FR-016: T025, T060. FR-017: T050.
FR-020: T060. FR-021: T066, T071. FR-022: T022, T049, T066. FR-023: T026, T066. FR-024: T021, T040. FR-025: T026, T051. FR-026: T066, T072. FR-027, FR-028, FR-030: T051. FR-029: T050, T067. FR-031: T040. FR-032: T050, T061. FR-033: T022, T049. FR-034: T040. FR-040: T025, T050. FR-041: T024, T050, T076. FR-042: T023, T062.
FR-043: T061. FR-044: T023. FR-045: T050, T062. FR-050 to FR-053, FR-056: T027, T062, T068. FR-054: T063. FR-055: T045. FR-060, FR-061: T013. FR-062: T010, T012. FR-063: T090. FR-064: T078. FR-065: T035. FR-066: T001.

---

## G1 — Start (sequential)

### T001 — Start check

**Files:** new `EV/records/start.md`. **Proves:** FR-066; SC-026 (evidence). **Text:** plan 11 step 0, 3.5, C1.

1. `git status --porcelain -- apps/krate-demo tools .github` is empty, else `blocked` with the names; nothing is written before this holds.
2. `start.md`: exactly one line `## Phase base: <40 hex>` with `git rev-parse HEAD`; the changed and untracked files of `git status --porcelain` by name, which are not this phase's work; `node --version` (24.15 or later, which jsdom needs).
3. **One table row per phase** for 18, 19, 20, 22, 23, 25 and 26: in the tree or not, with the commit (`git log --format=%H -1 -- <a file of that phase>`) and the overall status line of its `compliance.md`, quoted. For each: new commands, options, demo-file members, action types, artifact kinds, contracts.
4. **The table of places:** every command and every option of `src/cli/usage.ts`, read as a whole file, each with its view and action from plan 3.5, or the reason why it has none. A command or option that plan 3.5 does not know gets a place by the same principles (an action of the view of its workflow step; no message with a path; `needsSavedText` when it reads `demo.json`)
   and is listed under "Differences".
5. **Find again by name,** each quoted with its present declaration: `readInputs`, `requireCurrentInputs`, `runConfigurationOf`, `statusCommand`, `narrationStatus`, `assemblyStatus`, `DEMO_SCHEMA_VERSION`, `narrationLines`, `removedSegmentLines`, `readLockState`, `writeFileAtomic`, `snapshotPartFingerprint`, `isSafeKey`, `INPUT_FORMATS`,
   `ACTION_KINDS`, `$defs.action`, `SignalSeam`, `CliIo`, and every function of `tests/helpers/workflow-chain.ts`. A change that breaks a signature of plan section 3 is named under "Differences" with the smallest adaptation.
6. **Counts:** the demo files of SC-006 (122 at the plan's base); the closing lines of `node tools/lint-demo-no-ai.js` and `node tools/lint-demo-plugin-names.js`; the contract globs of `package.json`; the output of `npm view electron@45.8.2 version` and whether Electron 45 is still a supported line (https://www.electronjs.org/docs/latest/tutorial/electron-timelines).
7. **Last, the stops.** `start.md` is complete before one of them is returned:
   - a phase of the list "later phases" is not in the tree: `blocked`, with its number (the main loop decides whether this phase starts without it; the design then works, because only commands that exist get a row);
   - `ORCH_LANE` in `.claude/workflows/krate-demo-phase.js` does not name `editor`: `blocked`, "the main loop adds the text of Precondition 2";
   - Electron 45 is no longer supported: `blocked`, with the current version and plan section 12, row 3.

**Verify:** the seven phases, the phase base line and every option of `usage.ts` are in the file. T035's `start-record.test.mjs` checks the form later. **Gate:** none.

---

## G2 — The package and the shared surface (sequential)

### T010 — The editor's package

**Files:** new `ED/package.json`, `ED/package-lock.json`, `ED/tsconfig.json`, `ED/tsconfig.page.json`, `ED/tsconfig.test.json`, `ED/eslint.config.mjs`, `ED/vitest.config.ts`, `ED/vitest.quiet.config.ts`, `ED/vitest.window.config.ts`, `ED/build-page.mjs`, `ED/tests/unit/package.test.ts`; one placeholder source each for the two projects,
`ED/src/core/editor.ts` and `ED/src/page/page.ts`; edited `eslint.config.mjs` (ignore `editor/`), root `.gitignore`, root `.gitattributes`. **Proves:** SC-021, FR-062, DS12. **Text:** plan 5, 8.1, 8.2.

**Test first.** `package.test.ts`:
- "exact pins": every version of `dependencies` and `devDependencies` matches `^\d+\.\d+\.\d+$`; the maps equal plan section 5 word for word: `ajv` 8.20.0; dev: `electron` 45.8.2, `jsdom` 31.0.1, `@types/jsdom` 30.0.0 and the application's versions of `typescript`, `typescript-eslint`, `eslint`, `@eslint/js`, `@types/node`, `vite`, `vitest`,
  read from the application's `package.json`; `private`, `"type": "module"`, `"main": "src/window/main.ts"`, `engines.node` `^24.12.0`.
- "strict options": each of the three tsconfigs, with `extends` followed, has the application's strict options with the same values; the page project has `DOM` in `lib` and no `types`; the other source project has no `DOM`.
- "lint rules": every rule of `strictTypeChecked` has the same value as there, and `reportUnusedDisableDirectives` is `error`.
- "a disable directive has a reason": in every script below `ED/` outside `node_modules` and `dist`.
- "three groups": the three vitest configurations collect disjoint folders; the quiet one has one worker and 120 s; the ordinary one 30 s and at most 10 workers.

**Implement.** The files of plan 8.1 with the scripts of 8.2. `tsconfig.page.json` has `rootDir: src`, `outDir: dist`, `rewriteRelativeImportExtensions`. ESLint judges each file with the types of its own project. `build-page.mjs` runs `tsc -p tsconfig.page.json` with the package's own compiler, empties `dist/` first (that folder by its full name) and writes `dist/stamp.json`; it exports
`pageStamp(editorDir): string`, the SHA-256 over the sorted relative names and bytes of `src/page/` and `src/shared/`, and `main`. The lockfile comes from `npm install --package-lock-only`, then `npm ci`; no Electron program is downloaded (check: `node_modules/electron/dist` is absent). `.gitignore`: `apps/krate-demo/editor/dist/`.
`.gitattributes`, with a comment that names this phase: `apps/krate-demo/krate-demo-editor.cmd text eol=crlf`, `apps/krate-demo/contracts/editor/fixtures/** text eol=lf`, `apps/krate-demo/editor/tests/fixtures/** -text`.

**Verify:** the EDITOR lane's four commands exit 0; the application's `typecheck` and `lint` exit 0. **Gate:** ORCH, EDITOR.

### T011 — The shared types and a placeholder for every module

**Files:** new `ED/src/shared/{messages,views,edits,json-text}.ts`; new placeholders `ED/src/core/{editor,parsed-demo,working-text,segment-edits,validation,project-files,form-model,catalog-fields,command-table,command-line,command-runner,project-state,segment-table,settings,steps}.ts`, `ED/src/command/{command-process,entry}.ts`,
`ED/src/page/{page,start,dom,choice-list,action-form}.ts`, `ED/src/page/views/{plugin,author,demo-file,run,voice,video,segments}.ts`, `ED/src/page/{index.html,style.css}`, `ED/src/window/{main,shell,window-options,guards,start}.ts`, `ED/src/window/preload.cjs`; new `ED/tests/unit/shared-types.test.ts`.
**Proves:** PD28; the base of SC-002, SC-012 and SC-016. **Text:** plan 3.1 to 3.10, the signature blocks; corrections 4 to 6.

**Test first.** `shared-types.test.ts`: "shared stands alone": no file of `shared/` imports from outside it, and none of `page/` from outside `page/` and `shared/`; "names are unique": `VIEW_IDS`, `ACTION_IDS`, `QUESTION_KINDS`, `CONTROL_NAMES` have no double, and `CONTROL_NAMES` holds every `ACTION_IDS`; "one place per action": `KeptChoice` and `Choice` as listed in
plan 3.1 (a compile-time table).

**Implement.** All types and constants of plan 3.1, 3.2 (`DemoEdit`), 3.4 (`Shape` to `CatalogList`) and 3.7 (`StatusState` to `SegmentTable`) are written **whole and real**; only functions are placeholders, with the number of the task that fills them.
- **`ACTION_IDS`, frozen:** `choose-new-project`, `choose-module`, `create-project`, `open-project`, `open-known-project`, `choose-host`, `choose-sidecar`, `read-plugin-data`, `choose-pack-folder`, `export-pack`, `open-demo-file`, `save`, `undo`, `redo`, `validate`, `copy-report`, `remove-segment`, `move-segment-up`, `move-segment-down`, `add-action`, `remove-action`, `move-action-up`,
  `move-action-down`, `add-item`, `remove-item`, `choose-run-configuration`, `save-run-configuration`, `choose-render-configuration`, `save-render-configuration`, `run`, `run-segments`, `trial`, `resume`, `choose-script-folder`, `write-script`, `choose-voice-folder`, `import-voice`, `accept-voice`, `choose-voice-file`, `re-import-voice`, `preview`, `open-preview`, `export`, `open-final`,
  `re-record`, `re-record-all`, `re-assemble`, `remove-old-recordings`, `show-state`, `copy-output`, `pause`, `continue`, `stop`; and for each command or option of a later phase that `start.md` lists, the action of its place (`choose-sound-file`, `import-input`, `choose-earlier-snapshot`, `catalog-diff`, `choose-other-project`, `check`).
- `CONTROL_NAMES` = these plus `view-tab`, `field`, `suggestion`, `finding`, `answer`, `text-view`, `segment-box`, `next-part`.
- The additions of plan 3.5 for the later phases (`KeptChoice`, requests, the list of preset IDs in the state, `CatalogList` with `inputs`) are written now, as far as `start.md` has the command.
- `core/context.ts` is **not** made here (T050). `editor.ts` declares `WindowPort`, `EditorOptions`, `Editor` and `createEditor` until then.
- `page/dom.ts` holds, whole, `export interface ViewContext { readonly document: Document; readonly state: EditorState; send(message: EditorRequest): void; show(view: ViewId, controlId?: string): void; readonly local: Map<string, string> }`; `local` is what the page keeps between two drawings (the open finding, the part of a long list). Each view module exports
  `<name>View(context: ViewContext): HTMLElement`.
- `window-options.ts`: every constant and `windowOptions` whole (data only), `PAGE_FILES` with exactly the modules above.
- **The proof by assignment** (plan 3.1): `core/project-state.ts`, `core/validation.ts` and `core/form-model.ts` hold one typed assignment each from the application's `StatusLine`, `StatusState`, readiness segment, `ValidationReport` and finding to the types of `views.ts`, without a cast. So a new state of the application does not compile.

**Verify:** all three projects of `npm run typecheck` exit 0; `npm run build` writes one module for each entry of `PAGE_FILES`. **Gate:** ORCH, EDITOR.

### T012 — The settings contract and the contract folder in three places

**Files:** new `contracts/editor/editor-settings.schema.json`, `contracts/editor/editor-settings-contract.test.mjs`, `contracts/editor/fixtures/valid/*.json`, `contracts/editor/fixtures/invalid/*.json` with `index.json`; edited `package.json` (`test:contracts`), `.github/workflows/demo-ci.yml` (step "contract tests": glob, error text, count text), `tools/hooks/guard-ci-gates.js` (the
application's entry of `NODE_SUITES`); edited `ED/tests/unit/package.test.ts` (one case). **Proves:** SC-021 (second half), FR-062, FR-016 (form). **Text:** plan 4.

**Test first.** `editor-settings-contract.test.mjs` in the form of `contracts/assembly/assembly-contract.test.mjs` (Ajv from the application's package): each valid fixture passes (`minimal`: no host and no project; `full`: host, one project with and one without a sidecar); each invalid one fails with exactly the `[keyword, instancePath]` pairs of `index.json`: another
`schemaVersion`, no `projects`, an unknown member at the top and in a project, an empty `hostProgram`, `folder` and `sidecar`, a project without `folder`, a text in place of an object; 201 projects, made in the test; the schema's `$id` is `urn:krate-demo:editor-settings:v1`. `package.test.ts`, "three lists": the folder `contracts/editor` is in `test:contracts`, in the CI
step and in the commit gate, and has at least one test file.

**Implement.** The schema of plan 4 word for word; the three lists, the new glob last in each. The CI step's three texts get "and editor".
**Verify:** `npm run test:contracts`; `node tools/lint-gate-mirrors-ci.js` exit 0; `npx vitest run tests/unit/contract-globs.test.ts` unchanged and green. **Gate:** ORCH, EDITOR, TOOLING.

### T013 — Both lints read the editor

**Files:** edited `tools/lint-demo-no-ai.js`, `tools/lint-demo-plugin-names.js`; edited `ED/tests/unit/package.test.ts` (one case). **Proves:** SC-015, FR-005, FR-060, FR-061. **Text:** plan 8.4 as a whole.

**Test first.** New cases in both `--self-test`s, run red before the rules exist. For the no-AI check, one planted hit and its clean counterpart each:
- a model package in `editor/package-lock.json`, `electron-updater` and `update-electron-app` in `editor/package.json` (`deny-dependency:network`), and their import;
- `editor-remote-address`: `https:` and `//host` in an attribute, `url()` and `@import` of a `.html` and a `.css`; a remote string in `editor/src/` and in `editor/start.mjs`; clean: `app://editor/`, a relative name;
- `editor-policy`: a third source in a policy string; clean: the real `CONTENT_POLICY`, read from `window-options.ts`;
- `stack-network`: `net`, `autoUpdater`, `crashReporter`, `pushNotifications` each by import, `require` and destructuring; a default and a namespace import of `electron`; each call `.openExternal(`, `.downloadURL(`, `.resolveHost(`, `.setProxy(`, `.fetch(` below `editor/src/`, and one in `editor/start.mjs`;
- `page-network`: `RTCPeerConnection`, `webkitRTCPeerConnection`, `WebTransport`, `sendBeacon`, bare and after a dot, below `editor/`; the same outside `editor/` is not reported by this rule;
- a `fetch` in a page script; a hit and a file name of the `mcp-server` rule in `editor/dist/`: 0 hits; the same beside it: reported.
For the plugin names: a name below `editor/src/` is reported, the same below `editor/dist/` and `editor/node_modules/` is not.
`package.test.ts`, "both checks read the editor": it runs both tools and compares the second number of their closing line with its own list of the files that the tool has to read; it runs them again with a planted `dist/` that the test makes in a **copy** of the tree in a temporary folder, with the same result.

**Implement.** The constants, rules, `GENERATED` skip and counts of plan 8.4. The closing lines become `lint-demo-no-ai: OK (<n> files, <e> of them in the editor)` and the like for the names. The header comments name the new rules and this phase. Rules for the rest of the application do not change.
**Verify:** all four commands of SC-015 exit 0. **Gate:** ORCH, EDITOR, TOOLING.

### T014 — The application's exports

**Files:** edited `src/cli/status.ts`, `src/cli/format-status.ts`, `src/cli/assembly-inputs.ts` (one type), `src/cli/validation-inputs.ts`, `src/cli/validate.ts`; new `tests/unit/editor-exports.test.ts`. **Proves:** the base of SC-001, SC-005 and FR-025; SC-018 (nothing printed changes). **Text:** plan 3.3 "The application's part", 3.7 "The application's part", 8.6.

**Test first.** `editor-exports.test.ts`, red by the missing exports:
- "projectStatus is what status prints": for a finished helper project (`buildAssemblyProject`), one with a stale segment and one without `demo.json`, `formatStatus(dir, r.status, r.narration, r.notChecked)` equals the output of `statusCommand` byte for byte;
- "contextOf without demo.json": it gives the same `ValidationContext` as `loadValidationInputs` for a project with a demo file, and still works when the file is missing;
- "assertCurrentInputs": with a status report where `plugin-build` or `plugin-metadata` is missing, not recorded or stale it throws what `requireCurrentInputs` throws, code and message equal; it reads no file (the folder is gone);
- "runConfigurationOf": missing file `undefined`; broken file `E_RUN_CONFIGURATION`;
- "narrationLines and removedSegmentLines": the lines equal those in `status` and `preview` for the same project; `removedSegmentLines` accepts a plain `{ segments: [{ id }] }`.

**Implement.** Pure moves: `projectStatus(pm): Promise<{ readonly status: StatusReport; readonly narration: NarrationStatus; readonly notChecked?: string }>`; `assertCurrentInputs(status)`; `contextOf(pm, runConfiguration)`; `runConfigurationOf` beside them; `narrationLines` exported; the `demo` parameter of `removedSegmentLines` becomes
`{ readonly segments: readonly { readonly id: string }[] }`. No text, code, order of refusals or import of a host module changes. What a later phase has moved already (`start.md`) is not moved again.
**Verify:** the application's whole vitest suite is green with no other test file changed. **Gate:** ORCH.

### T015 — The chain helper takes a whole command line

**Files:** edited `tests/helpers/workflow-chain.ts`, `tests/unit/workflow-chain.test.ts` only by **new** cases. **Proves:** the base of SC-001 (DS13). **Text:** plan 8.6 row 6; correction 8.

**Test first.** New cases: "run takes what runCli takes": `chain.run(['status', dir], io)` equals `runCli` for the same arguments; `chain.run(['run', dir, '--host', hostExe, '--segment', id], io)` counts one host start; `chain.run(['import-voice', dir, '--from', folder], io)` reads the files of **that** folder and writes none there; an unknown name gives what `runCli` gives;
"the user's part stays in command": `chain.run(['init', ...])` copies no `run-configuration.json`, `chain.run(['metadata', ...])` writes no `demo.json`.

**Implement.** `Chain` gets
- `run(argv: readonly string[], io: CliIo): Promise<ExitCode>`: the present `perform` with the arguments that the caller gives, on the same fakes, with the redirection of the process variables and the restore in `finally`;
- `readonly installation: { readonly module: string; readonly hostExe: string; readonly sidecar: string }`;
- `writeVoices(folder: string): void`: the lines that write one stand-in file per voice.
`command` is built on `run` and `writeVoices` and keeps what stands for the user. Commands of later phases (`import-input`, `catalog-diff`, `check`) go through `run` with the fakes that those phases gave the helper.
**Verify:** every existing case of `workflow-chain.test.ts` and every user of the helper is green and unchanged. **Gate:** ORCH.

---

## G3 — Leaf modules, helpers [P]

Every task fills its own placeholder files and writes its own tests. No task needs another one of this group.

### T020 — [P] Messages

**Files:** `ED/src/shared/messages.ts`; new `ED/tests/unit/messages.test.ts`. **Proves:** SC-012 "Messages", FR-003, FR-004, PD8.

**Test first.** One accepted example for each `op` (a table whose keys must equal the `op`s of the type, by a compile-time check) and for each member of `edit`; refused with `null`: an unknown `op`, no object, an array, `null`; for each `op` an added member (`path`, `x`, `entryFile`), each missing member, each member with a wrong type; `choose` with `voice-file` without `narrationId`
and any other choice with one; an unknown `what`, `which`, `kind`, command name; a negative or broken `revision`, `index`, `start`, `end`. "No member for a place on the screen, a path or an entry file": the member names of the table are compared with a list of forbidden words. `parseRequest` never throws (a proxy whose getters throw gives `null`).

**Implement** `parseRequest`: a table from `op` to a closed list of members with one check each. The rows of later phases as T011 typed them. **Gate:** EDITOR.

### T021 — [P] Positions in a JSON text

**Files:** `ED/src/shared/json-text.ts`; new `ED/tests/unit/json-text.test.ts`. **Proves:** the base of SC-008 and FR-026. **Text:** plan 3.2, PD10.

**Test first.** For every valid demo file below `tests/fixtures/demo-files/` (found by walking): for every pointer of the parsed value, `JSON.parse(text.slice(node.start, node.end))` equals the value there, and `nameStart` stands at the name's quote. Hand-written texts: compact; odd spacing, tabs, CR LF; `1.50e0`; escaped quotes, `\u0041`, a surrogate pair in a name and in a value; a byte
order mark in front; an empty object and an empty array; two members with one name (the last one counts, as for `JSON.parse`). `nodeAt` with `~0` and `~1`; `null` for what is not there. `nearestNodeAt`: a missing member gives its object, a missing index its array, with the pointer that was found; `""` gives the root. Depth 5000 raises no stack overflow or is refused with a clear error.

**Implement** about 120 lines without a package. **Gate:** EDITOR.

### T022 — [P] Form model and catalog fields

**Files:** `ED/src/core/{form-model,catalog-fields}.ts`, the function `formOf` in `ED/src/shared/views.ts`; new `ED/tests/unit/{form-model,catalog-fields}.test.ts`. **Proves:** SC-008 (forms), SC-024 (map), FR-022, FR-033. **Text:** plan 3.4.

**Test first.** `form-model.test.ts`: "every action type has a form": the forms equal `ACTION_KINDS` as a set of `type` and `action`; the fields of three forms (`set_parameter`, `midi play_events`, `presentation highlight`) as whole values, `required` included; each kind of `Shape` occurs; "a planted type": a new branch in a copy of the schema gets a form without a code change; "a planted
shape" that the table does not know becomes `json`; `formOf` for a complete action, one with only its constants, an unknown type and no object (`null`). `catalog-fields.test.ts`: `catalogMembers(schema)` equals the keys of `CATALOG_FIELDS`; a planted ID member makes the comparison fail; no key points to a list that the schema's own `catalogId` or `elementId` contradicts.

**Implement.** `buildFormModel` reads `$defs.action`, follows `$ref` (also into the common presentation schema), and flattens `oneOf`. The map of plan 3.4, with `inputId` when `start.md` has it. **Gate:** EDITOR.

### T023 — [P] The command process

**Files:** `ED/src/command/{command-process,entry}.ts`; new `ED/tests/unit/command-process.test.ts`; new `ED/tests/helpers/process/echo-entry.ts`. **Proves:** FR-042, FR-044, DS4 (the unit half of SC-010). **Text:** plan 3.6, C2, PD6.

**Test first.** With a fake `CommandHost` and a given `RunCommand`:
- output goes to the streams as it comes; the exit code is set, `disconnect` is called once, `process.exit` never;
- a `stop` before the command registers a handler is delivered in a later turn of the event loop, not inside `on`; not when the handler was taken off again; a `stop` afterwards calls the registered `SIGINT` handler; two stops call it once; `disconnect` does the same as `stop`; a command that registers none runs to its end;
- `pause` and `continue` reach `stdinLines` as lines; those that came before the command asked are kept, in order, and the first comes in a later turn; `close()` ends the iteration;
- an unknown message is ignored; an `error` on `stdout` and on `stderr` is swallowed, and the listener is there before the command starts.
With a real child (`echo-entry.ts`, detached, IPC, one of its own children): after the test's stand-in parent was killed, the child sees `disconnect`, runs its cleanup and ends its own child; the test waits for the process IDs to be gone.

**Implement** `runCommandProcess` as in plan 3.6, items 1 to 5; `entry.ts` is the two lines with `runCli`. **Gate:** EDITOR.

### T024 — [P] Command table, command lines, runner

**Files:** `ED/src/core/{command-table,command-line,command-runner}.ts`; new `ED/tests/unit/{command-table,command-line,command-runner}.test.ts`. **Proves:** SC-002 (first half), FR-011 to FR-013. **Text:** plan 3.5.

**Test first.**
- `command-table.test.ts` "every name and option": names and options are read from every exported `*_USAGE` text of `src/cli/usage.ts`; the table equals them, 0 missing, 0 extra; `presentation` is the only one without a place; each option is accepted by `parseCommand`; a planted option in a copy of a usage text fails; each place names a `ViewId` and an `ActionId`; `needsSavedText` as in plan 3.5,
  with the later rows of `start.md`.
- `command-line.test.ts`: one row per request with the exact argument list, for `run` all four plans; every result is accepted by `parseCommand`; a folder with a space, a segment ID that starts with a dash (in the form `--segment=<id>`, so that it is no option) and a path with `&` stay one argument each. **The meaning** of the exit codes 0, 1, 2, 4, 5, 6 and of `null`, word for word.
- `command-runner.test.ts`, with small real child scripts made in the temporary folder: output of both streams arrives in order and complete before `ended` settles; the exit code; `null` after a kill; a missing program gives `null` and the system's message in the output; the options of `spawn` (`detached`, `windowsHide`, no shell, the `ipc` channel) by a recording fake; the environment has no
  `ELECTRON_RUN_AS_NODE`.

**Implement** as in plan 3.5. `COMMAND_TABLE` is `Readonly<Record<CommandName, CommandRow>>`, so a missing name does not compile. **Gate:** EDITOR.

### T025 — [P] Writing files, settings, steps

**Files:** `ED/src/core/{project-files,settings,steps}.ts`; new `ED/tests/unit/{project-files,settings-file,steps}.test.ts`. **Proves:** FR-016, FR-040 (the writer), parts of SC-011 and SC-013. **Text:** plan 3.3 "Order in `writeProjectFile`", 3.8 "settings", 4; C5.

**Test first.** `project-files.test.ts`: no lock: the bytes are there, and no temporary file is left; a `live` lock (a child process of the test holds it) and an unreadable one: `why: 'locked'`, the file keeps its bytes, the text has the lock's path, run and process ID as far as they can be read, and does not begin with a command name; a `stale` lock does not refuse; `expected` differs, the
file was deleted, or it appeared: `changed-outside`; a write-protected file: `failed` with the system's message. `settings-file.test.ts`: a round trip; the version is checked before the schema; another version, no JSON and a schema error are each renamed to `editor-settings.<date and time>.set-aside.json` with the bytes kept, and the result names it; the newest project first, a 201st pushes
the oldest out; an unchanged value writes nothing. `steps.test.ts`: the ten names equal the headings `Step 1` to `Step 10` of `GUIDE.md`; the texts for steps 2 to 4 name no plugin.

**Implement.** `writeProjectFile` with `readLockState` and the application's `writeFileAtomic`; `loadSettings`, `saveSettings`; the texts. **Gate:** EDITOR.

### T026 — [P] Inputs, parsed demo file, states

**Files:** `ED/src/core/{validation,parsed-demo,project-state}.ts`; new `ED/tests/unit/{validation-inputs,parsed-demo,project-state}.test.ts`. **Proves:** FR-023, FR-025 (inputs), FR-015 (readers), FR-050 (source). **Text:** plan 3.1 `parseDemoText`, 3.3 `loadInputs`, 3.7 `readProject`.

**Test first.** `validation-inputs.test.ts`, on helper projects: current inputs give the context of `loadValidationInputs`; missing or stale metadata and a broken `run-configuration.json` give `ok: false` with the application's own message; `loadInputs` never rejects, and it asks for no second `status()` (counted). `parsed-demo.test.ts`: `null` for no JSON, no object and no segment list; a
member that is missing or has another type is `null`, and the indices are those of the text; every valid fixture. `project-state.test.ts`: for a finished project, one with a stale segment, one without `demo.json` and one with a `demo.json` that is no JSON: `status` and `narration` equal `projectStatus`; `savedDemo` is that of the disk; `entries` and `replayMap`; both `ConfigurationView`s with
the reader's message for: not JSON, another version, a wrong member, valid, missing (`run`: the reader's message; `render`: `ok` and "the defaults apply"). It writes nothing (`listTree` before and after).

**Implement** with T014's exports; no rule of its own. **Gate:** EDITOR.

### T027 — [P] The segment table

**Files:** `ED/src/core/segment-table.ts`; new `ED/tests/unit/segment-table.test.ts`. **Proves:** SC-005 (table), FR-050 to FR-053, FR-056. **Text:** plan 3.7 as a whole; the row 005 of plan 9.2.

**Test first.** One row per state, each compared as a whole `SegmentTable`: each of the three replay artifacts and the voice in `stale`, `missing`, `modified`, not recorded; `needs_rerecording`; `does_not_fit`; unusable voice; a removed segment with and without a segment to re-record; a changed segment ID; all current; two segments with one ID; no narration entry; an entry whose ID is no safe
key; "unreadable render configuration", "narration not judged", "no demo file", "demo file is no JSON"; "new build, one segment never recorded"; "new build, one segment edited too"; "every segment edited, same build"; and `makesVideoOutOfDate` for: re-recorded after the video, voice after the video, render settings changed, video missing. The spec's explicit pairs: a removed segment:
`reAssemble` false and `removeOld` the first ID; a changed ID: `reRecord` of the new one and `removeOld` null. `advice` and `removedAdvice` equal the lines that `narrationLines` and `removedSegmentLines` give for the same reading. The readings are written by hand in the types of `project-state.ts`.

**Implement** `segmentTable`, pure. **Gate:** EDITOR.

### T028 — [P] Window options and guards

**Files:** `ED/src/window/{window-options,guards}.ts`; new `ED/tests/unit/{window-options,guards}.test.ts`. **Proves:** SC-012 "Settings of the window", FR-002, FR-045 (guards). **Text:** plan 3.10, 5 "Requests that Electron makes by itself".

**Test first.** `window-options.test.ts`: `windowOptions`, `CONTENT_POLICY`, `LAUNCH_SWITCHES`, `SCHEME` and `WEBRTC_POLICY` equal the values of plan 3.10, written out in the test; no `alwaysOnTop: true`, no `bypassCSP`; `PAGE_FILES` has `index.html`, `style.css` and exactly one module for each file of `page/` and `shared/`, found by walking the folder, each with its type; `index.html` has one script and
one style sheet, both relative. `guards.test.ts`: with a fake process a listener on both events and on both streams; an error on a stream is swallowed; an exception and a rejection reach `report` and `stderr` as text, and nothing is thrown, also when `stderr` itself fails.

**Implement** `installGuards`; correct `window-options.ts` where the test shows a difference. **Gate:** EDITOR.

### T029 — [P] The start without Electron

**Files:** `ED/src/window/start.ts`; new `ED/tests/unit/start.test.ts`. **Proves:** SC-022 (the unit half), FR-008. **Text:** plan 3.10 `Platform`, `startEditor`, `settingsFolder`.

**Test first.** With a fake `Platform` and a fake `Editor`: the order is folders, single instance, window; a second start says "The Krate Demo editor is already open.", exits with 3, opens 0 windows and reads and writes no settings; `onSecondStart` calls `secondStart` of the running editor; an error before the window is shown is said and exits with 1. `settingsFolder`: the variable wins; without it
`%LOCALAPPDATA%\Krate Demo Editor`; without both a clear error.

**Implement.** `createEditor` is given to `startEditor` through a default argument, so the test needs no core. **Gate:** EDITOR.

### T030 — [P] The launcher

**Files:** new `krate-demo-editor.cmd`, `ED/start.mjs`, `ED/tests/unit/launcher.test.ts`. **Proves:** SC-017 (launcher), FR-001. **Text:** plan 3.11.

**Test first.** In the manner of `tests/unit/launcher.test.ts`, started by its path from a folder with a space in its name:
- `--version` prints `krate-demo-editor <version>` and exits 0; another argument gives the usage and exit 2; the `.cmd` has CR LF ends and its three lines;
- in a **copy** of the editor's folder in the temporary folder (`start.mjs`, `build-page.mjs`, `package.json`, `src/page`, `src/shared`): without `node_modules/electron/path.txt`, or with one whose program is missing: exit 1 and `npx install-electron --no` in the text; with a stamp that does not fit the sources, or none: exit 1 and `npm run build`; 0 processes started in both;
- with a stand-in program in the copy (a small `.cmd` or a copy of `node.exe` that writes its arguments and environment into a file): it gets the editor's folder and `--node-exe=<this node.exe>`, no `ELECTRON_RUN_AS_NODE`; exit 0 is passed on; exit 3 gives the sentence about the open editor.
`start.mjs` never imports `electron` (checked in its source).

**Implement** as in plan 3.11, with `pageStamp` of `build-page.mjs`. **Gate:** EDITOR.

### T031 — [P] The fake Electron

**Files:** new `ED/tests/helpers/electron-fake.ts`, `ED/tests/unit/electron-fake.test.ts`. **Proves:** the base of SC-012 (`shell.test.ts`). **Text:** plan 9.1.

`fakeElectron(): { readonly parts: ElectronParts; readonly calls: readonly { readonly name: string; readonly args: readonly unknown[] }[]; emit(target: 'app' | 'window' | 'contents', event: string, ...args: unknown[]): { readonly prevented: boolean }; handler(name: string): (...args: unknown[]) => unknown }`. It keeps every handler, option and call; `handler` throws when the
handler was never registered, so a missing registration is a red case. **Test first:** a registered handler is called with an event of the test; `preventDefault` is seen; a call is listed with its arguments; a missing handler throws. **Gate:** EDITOR.

### T032 — [P] Elements and the list control

**Files:** `ED/src/page/{dom,choice-list}.ts`; new `ED/tests/helpers/press.ts`, `ED/tests/unit/{dom,choice-list}.test.ts`. **Proves:** the base of SC-012 "Text stays text", SC-016 and SC-024. **Text:** plan 3.9 "Controls are made in one place", "`choice-list.ts`"; 9.1 `press.ts`; C9, PD12, PD13.

**Test first,** each with its own `JSDOM` object in the `node` environment. `dom.test.ts`: a string child becomes a text node (`<img onerror=x>` gives 0 elements and the same text); `el` refuses `innerHTML`, `title`, `style` and an `on…` text; the one maker of controls asks for a name of `CONTROL_NAMES`, an `id` and a label, and gives an element that takes the focus, has `data-control` and an
accessible name. `press.ts`: Enter and Space on a native button click it unless the key was prevented; no other key does. `choice-list.test.ts`: roles `combobox` and `listbox`; typing filters by ID or name without regard to case; at most 50 are shown; arrow keys, Enter and Escape; a text that is in no list is kept as typed; the list is an element inside the page; with no names it offers nothing and
accepts text; fixed values and action types through the same control.

**Implement.** The page never uses a global `document`. **Gate:** EDITOR.

### T033 — [P] The bench

**Files:** new `ED/tests/helpers/{bench,chain-start,states,temp-dir}.ts`, `ED/tests/unit/helpers.test.ts`. **Proves:** the base of every core and page test. **Text:** plan 9.1; correction 3.

**Frozen for G4 to G7:**

```ts
export interface Bench {
  readonly editor: Editor; readonly settingsDir: string; readonly env: NodeJS.ProcessEnv;
  readonly calls: readonly { readonly name: keyof WindowPort; readonly args: readonly unknown[] }[];   // without `send`
  readonly starts: readonly { readonly argv: readonly string[]; readonly running: RunningCommand }[];
  readonly updates: readonly EditorUpdate[];
  readonly state: EditorState;                                    // all updates merged
  readonly document: Document | null;                             // with `page: true`
  send(message: unknown): Promise<Reply>;                         // through structuredClone, as Electron does
  until(what: (state: EditorState) => boolean): Promise<void>;    // looks after each update; no timer
  free(): Promise<void>;                                          // no command, question, dialog or step of a flow
  choose(what: Choice, answer: string | null, narrationId?: string): Promise<Reply>;   // the dialog's answer, given at once
  holdDialog(): { answer(value: string | null): void };           // the next dialog stays open
  answer(answer: string): Promise<Reply>;                         // to the open question
}
export function openBench(options: { readonly root: string; readonly start?: StartCommand; readonly env?: NodeJS.ProcessEnv; readonly project?: string; readonly host?: string; readonly sidecar?: string; readonly page?: boolean }): Promise<Bench>;
export function chainStart(chain: Chain): StartCommand;
export function emptyState(changes?: Partial<EditorState>): EditorState;       // states.ts: for tests of single views
export function finishedState(): EditorState;                                  // three segments, narration, findings, suggestions, names of `example_synth`
```

`project`, `host` and `sidecar` go into a settings file that is written before the start, and `openBench` opens the project. **Test first** (`helpers.test.ts`): `chainStart` on a real chain runs `init` and `status` and gives output and exit code; `send` breaks a message with a function; `until` settles on an update; the states type-check and have no `undefined`; the temporary folder goes away. If
the application's `useTempDir` works from this package, `temp-dir.ts` only exports it again; else it is a small one of its own (the application's `vitest` is another copy of the package). `openBench` itself is not called here: the core is a placeholder.
**Gate:** EDITOR.

### T034 — [P] The lanes' helpers

**Files:** new `EV/lane-common.mjs`, `EV/lane-common.test.mjs`. **Proves:** the base of SC-019. **Text:** plan 10, first paragraph and "The sampler".

It takes `checkList`, `sha256File`, `writeJson`, `redactor`, `buildProblems`, `checkInstallsOff`, `busyMachine`, `hostProcesses`, `headCommit`, `PHASE_TREE`, `abs`, `errText` from `P16/lane-common.mjs` and has its own `RECORDS_DIR`, `SCRATCH_DIR = 'F:/tmp/krate-demo-phase24'` and `phaseBase()`. New:
- `startTreeSampler(rootPid, { periodMs, out })`: the C# reader of `P5/lane-common.mjs`, copied with its row layouts (that file is not edited), with one addition: at each reading the list of processes with their parents (`CreateToolhelp32Snapshot`). It never uses `Get-NetTCPConnection`.
- `treeOf(samples, root)`: a process stays in the tree by ID **and** start time, also after its parent has ended; an ID that is used again is not taken in.
- `judgeNetwork(samples, { judged, maxGapMs: 500 })`: the rules of SC-019: a listening TCP port in any process of the tree fails; a TCP connection or UDP endpoint that is not loopback fails in a judged program and is listed for another; a gap above 500 ms fails and is named; judged by whole path (`electron.exe` of `ED/node_modules`, the `node.exe` of the launcher).
- `registryNames(read)` and `newKeys(before, after)`: the keys of plan 10.

**Test first:** each rule on planted samples: a clean one; a port in `ffplay.exe`; a foreign address in `electron.exe` and in `krate_demo_host.exe`; a gap of 501 ms; a grandchild whose parent has ended; a new uninstall key; a new `HKCU\Software\Krate …`. One short real sample of the test's own child process (0 endpoints), without a socket. **Gate:** EVID.

### T035 — [P] Path and start checks

**Files:** new `EV/check-paths.mjs`, `EV/check-paths.test.mjs`, `EV/start-record.test.mjs`. **Proves:** SC-018, SC-026.

- `check-paths.mjs`: `git diff --name-only <phase base>` with the untracked files against the list of SC-018 word for word; and no changed file below `tests/unit/` but `guide-doc.test.ts`, `workflow-chain.test.ts` (added lines only) and new files. Files that `start.md` names as changed before are left out by name. **Test first** on planted lists: one hit for each forbidden path, one for a changed old
  test, one for a removed line in `workflow-chain.test.ts`, a clean list.
- `start-record.test.mjs` reads `EV/records/start.md`: one phase base line; the seven phases, each with a state; every command and option of `src/cli/usage.ts` with a place or a reason. A planted copy without a phase and one without an option fail.

**Gate:** EVID.

---

## G4 — Working text, window, lanes; the core's tests, red [P]

T044 to T048 write tests against `createEditor`, which is a placeholder until T050. They compile and fail in the case. Every bullet of the SC and of its row in plan 9.2 is a case or an assertion.

### T040 — [P] The working text and the segment edits

**Files:** `ED/src/core/{working-text,segment-edits}.ts`; new `ED/tests/unit/{working-text,segment-edits}.test.ts`; new `ED/tests/fixtures/{compact,odd-spacing,crlf,unknown-members}.json`. **Proves:** SC-008 (text), SC-025, FR-024, FR-031, FR-034. **Text:** plan 3.2 as a whole, PD11, PD26, C3, C8.

**Test first.** `working-text.test.ts`:
- for every valid fixture and the four new ones, each form edit (`set` on an existing and on a missing member, `remove` of the first, a middle and the last, `insert-item`, `move-item`, `remove` of an item): the parsed file differs in that member only, the order of members is the same, and every character outside the range and its separators is unchanged;
- `set` with `0.50` writes `0.50`; into an empty object; the spacing of a new member is that of its neighbours;
- refused outside the list of what a form may touch: `/schemaVersion`, `/segments/0/id`, a reference, a shot, a pointer that does not exist;
- `text`: positions in LF form on a CR LF file, on one with mixed ends; inserted breaks take the form that the file uses most;
- opened and closed: the same bytes; an edit that is undone: `dirty` false; `saved` with an edit that came since: `dirty` true; a byte order mark is kept; bytes that are no UTF-8;
- 50 mixed edits, both views, undone one by one give the first text and redone the last; a new edit after an undo clears the redo list.
`segment-edits.test.ts`: SC-025 as a whole (removing; first to last, last to first, one place), judged with `validateDemo`; the pauses by position and the total length stay; a start time that does not change is not touched; another segment with the same ID keeps the narration and the shots; refused with a reason: no duration, two segments with one ID.

**Implement.** One edit is one entry of splices. **Gate:** EDITOR.

### T041 — [P] The window

**Files:** `ED/src/window/{shell,main}.ts`, `ED/src/window/preload.cjs`; new `ED/tests/unit/shell.test.ts`. **Proves:** SC-012 (`shell.ts` with fakes), FR-002, FR-003, FR-017 (`openFile`). **Text:** plan 3.10, all bullets; 7.

**Test first,** with `fakeElectron`, one case each: the window gets `windowOptions` and is shown once, at `ready-to-show`; `window.open` is denied; `will-navigate` and `will-frame-navigate` are prevented; both permission handlers refuse; the request filter cancels `https:`, `ws:`, `file:` and another `app:` host and lets the page's own address pass; a name that is not in `PAGE_FILES`, `..` and an encoded `..`
give 404; every answer, the 404 too, has the policy header, and each file its type; a message from another sender or without a frame is refused with 0 calls of `handle`; both dialogs get the window as their first argument and give `null` when cancelled; spell check off; the WebRTC policy; no menu; `close` is prevented and calls `closeAsked`; `WindowPort.close` destroys the window and ends the application;
`render-process-gone` loads the page again; `useFolder` sets `userData` and `sessionData` before the lock is asked.

**Implement** `shell.ts` (types only from `electron`); `main.ts` in the order of plan 3.10, with `installGuards` first and no top-level `await` on `whenReady`; it takes the Node.js program from `--node-exe=` and gives `processStarter` the shipped `entry.ts` by a constant path; `preload.cjs`: two functions under `krateDemoEditor`.
**Gate:** EDITOR.

### T042 — [P] Fake processes for the quiet group

**Files:** new `ED/tests/helpers/process/{fake-entry,fake-engine-host-child,fake-recorder-child,fake-tool-child,editor-child,live-project}.ts`, `ED/tests/unit/fake-processes.test.ts`. **Proves:** the base of SC-010 (DS13). **Text:** plan 1.2 third bullet, 9.1.

- `fake-entry.ts` calls `runCommandProcess` with a function that gives `runRunCommand`, `previewCommand`, `exportCommand` and `importVoiceCommand` fakes on a real clock; every other command goes to `runCli`. Each fake tool is a child process of its own that writes its process ID into a file of the test; the host child also writes the requests it got; the recorder child lives as long as a take; the tool child
  is `fakeFfmpeg` behind `createRunTool`, with a delay the test sets. The files' folder comes in **one** environment variable that only these test files read.
- `editor-child.ts`: a real core in a process of its own, with a recording window.
- `live-project.ts`: `prepareLiveProject(root)`: a project up to `validate` (and one up to `import-voice`) made with the chain helper, with two segments of about 4 s.

**Test first:** `fake-entry.ts` as a child runs `run` on the prepared project to exit 0; after its end every noted process ID is gone; a `stop` after the first `segment ... started` line gives exit 5 and `transport.panic` in the host's file. No shipped file under `ED/src/` names a file of `tests/` (checked by text). **Gate:** EDITOR.

### T043 — [P] Lanes B24 and E24

**Files:** new `EV/lane-b24.mjs`, `EV/lane-b24.test.mjs`, `EV/lane-e24.mjs`, `EV/lane-e24.test.mjs`. **Proves:** the rules of SC-019. **Text:** plan 10; spec "Lanes that need the user". Model: `P16/lane-b16-build.mjs`.

- **`lane-b24.mjs`** (no argument): exit 0 without a build, with a line that says so, when `buildProblems` finds nothing against `P16/records/lane-b16-profundum/result.json`; otherwise `checkInstallsOff`, `busyMachine`, then `cappedBuild` and `warningCheck` for `Profundum` and `krate_demo_host` in `build/krate-demo-probes`; the binaries hashed; the record of plan 10.
- **`lane-e24.mjs start`:** preconditions (B24's or B16's record usable, the Electron program there, the page's stamp current, no `krate_demo_host.exe` alive), each exit 2 with nothing started. Then an empty working folder, `KRATE_DEMO_EDITOR_DIR` in it, the registry list, `krate-demo-editor.cmd` started, the sampler until it ends. It prints the fifteen steps of the spec word for word.
- **`mark`:** the manifest entries and the SHA-256 of every file under `execution/segments/`, `media/segments/`, `voice/`; exit 2 when `krate-demo status` has an artifact that is not `current`.
- **`check --answers <7> --note "<text>"`:** exit 2 without a mark or with another number of answers; the checks of SC-019, each named: all `current`; the report belongs to `demo.json`; exactly one segment with other replay artifacts and 0 changed files and entries of all others; no `krate_demo_host.exe` or FFmpeg left; network; registry; the seven questions word for word, a "no" fails.
- Every path in a record passes through `redactor`.

**Test first,** with fakes and planted projects: each precondition; a clean check; one planted defect per check (a second changed segment, a changed voice, a changed manifest entry, a stale artifact, a listening port, a new key, a "no", a missing answer); no user path in a record. No real build, window or editor is started. **Gate:** EVID. Notes: "deferred to the main loop at close".

### T044 — [P] Red: the same project state

**Files:** new `ED/tests/unit/{same-state,shipped-entry}.test.ts`. **Proves:** SC-001. **Text:** plan 9.2 row 001.

`same-state.test.ts` on two chains with the same inputs: "commands and editor", "commands, then editor" (up to and including `run`), "editor, then commands". Editor operations only: `choose` with the paths of `chain.installation`, `command`, `run`, `import-voice`. Compared: artifact kinds and keys, all `current`; input records after run IDs, times and hashes of files that hold them are replaced; `demo.json`, both
metadata files, the report, the voice files and the subtitles byte for byte; the path sets, with run IDs numbered only below `execution/runs/`; the `status` texts but for the path. The comparison itself is shown to fail with one planted difference per kind. When later phases added kinds, the sets are compared, never a count. At the end: no path of the host, the sidecar or the voice folder is in a file that the CLI's
project does not have it in (SC-013).
`shipped-entry.test.ts`: `init`, `status`, `validate` through a core with `processStarter` and the shipped `entry.ts`; output and exit code equal `runCli` with the same arguments. **Expected red until G6.**

### T045 — [P] Red: locks, one segment, repeat

**Files:** new `ED/tests/unit/{locks,one-segment,repeat}.test.ts`. **Proves:** SC-003, SC-004, SC-005 (all but the table and the page). **Text:** plan 9.2 rows 003 to 005.

- `locks.test.ts`, "invalid" and "unsaved", both on the finished project, with the counts of starts and the hashes of `execution/`, `media/`, `voice/`, `render/`. The operations of "unsaved" are the eight of FR-029 (b) and those of later phases that `COMMAND_TABLE` marks `needsSavedText`.
- `one-segment.test.ts`: the three cases with three segments; every file of the other segments and their entries, voice files by narration ID; 0 host starts in the second case; after `re-assemble` everything `current`.
- `repeat.test.ts`: "out of date because of it", "way out", "all" (one `run` with exactly two `--segment`; the message of FR-056 with the number of segments before a start), "remove old recordings" (the question's text with 0 processes started), "shown again" (after a command, a save and focus), "unsaved edit does not change the table", "not offered is refused" for each repeat action.

**Expected red until G6.**

### T046 — [P] Red: changes from outside, leaving

**Files:** new `ED/tests/unit/{outside-change,leaving}.test.ts`. **Proves:** SC-009, SC-023. **Text:** plan 9.2 rows 009 and 023, every named case.

`outside-change.test.ts`: replaced and deleted, each with and without unsaved changes; "during a run" (the change is made by the start function while the command runs; reading and asking after its end); "open a demo file" (bytes, the chosen file untouched, "yes" and "cancel", 0 demo files made in a project without one); "report belongs to the file" after the three ways, and `import-voice` not refused; "save without a
change" (0 writes, 0 commands); a file changed while the editor was closed, then "Validate".
`leaving.test.ts`: three ways x three answers; "nothing unsaved: no question"; "held lock" (a child process holds it); "during a command" (both questions; order of process end, write and close; "cancel" and "no"); "page loaded again"; "stop while asked"; "ended while asked"; "edit while asked"; "dialog cancelled". Writes to `demo.json` are counted by a watcher on its bytes and times, not by a flag of the core.
**Expected red until G6** (the cases of switching the project may turn green with G5).

### T047 — [P] Red: one at a time, a quiet run

**Files:** new `ED/tests/unit/{one-at-a-time,quiet-run,before-run,one-editor}.test.ts`. **Proves:** SC-011, SC-012 "Quiet during a run" and "Before the run", SC-022. **Text:** plan 3.8 "The order of checks"; 9.2 rows 011, 012, 022.

- `one-at-a-time.test.ts`: **every message of 3.1 against every row of the table in plan 3.8**: it passes or is refused as the table says, and a refused one starts and writes nothing; a second command and a save while one runs; a lock of a live child process: the six commands give exit 6 with the message; save, `choose demo-file` and both configuration files refused, bytes equal, path, run and process ID in the text; the
  same with an unreadable lock; afterwards the save succeeds; for one success and one failure the shown output equals the command's, line by line, with the meaning beside it.
- `quiet-run.test.ts`: 0 calls of `focus`, `chooseFolder`, `chooseFile`, `openFile` and `close` between the start of a `run` and the end of its process, in the four cases of the spec; 0 commands for a `run` sent while a dialog is open; a second start during a `run` only sets `notice`.
- `before-run.test.ts`: the text of `GUIDE.md`, "Prepare the desktop", and the sentence about the plugin window are in the question before the first start; the trial asks nothing.
- `one-editor.test.ts`: a real core behind a fake `Platform`: SC-022's cases.

**Expected red until G6.**

### T048 — [P] Red: settings, configuration files, voice, report

**Files:** new `ED/tests/unit/{settings,configuration-files,voice-import,report-copy}.test.ts`. **Proves:** SC-013, SC-014, FR-054, SC-006 (report). **Text:** plan 9.2 rows 006, 013, 014; 9.3 row FR-054.

- `settings.test.ts`: only the test's folder is written; a file set aside, with a notice; a missing host, sidecar and project: shown as missing, 0 processes, one case each.
- `configuration-files.test.ts`: four texts x two files, each typed and chosen as a file: the reader's own message; bytes copied and the chosen file only read; an existing one replaced only after "yes"; the two texts for a missing file.
- `voice-import.test.ts`: a file of any name; the folder is new, holds only `<narration ID>.<extension>` and is gone afterwards, also after a failed and after a skipped import; skipped (`voice_recorded_for_old_text`), then accepted with `--confirm-text`; the IDs `..\..\x` and `nul`: 0 files written, 0 commands started; another extension is refused by name.
- `report-copy.test.ts`: "every fixture": the walked demo files, at least as many as `start.md` counted, each in a project with the fixture's snapshot, build and configuration, against the text `validate` prints for the same bytes; the list of rules that fit no project, each needed; `listTree` equal before and after. "edit and copy at once"; "no report": 0 clipboard writes and the message; "an older result is not shown".

**Expected red until G6** (`report-copy` until G5).

### T049 — [P] The action form

**Files:** `ED/src/page/action-form.ts`; new `ED/tests/unit/action-form.test.ts`. **Proves:** FR-022, FR-033 (the field), SC-024 (field half). **Text:** plan 3.4, 3.9 "Fields".

**Test first,** with `finishedState()` and a `JSDOM` object: a form for each `ActionForm` of the real schema: one field per member, required ones marked by a word; each `Shape` with its control and the `edit` message it sends on `change` (pointer, JSON text as typed: `0.50` stays); an emptied optional member sends `remove`; a number field with a text that is no number shows a sentence and sends nothing; an `id` field
offers the names of its own list and sends free text; lists: add, remove, move; an action list and an `events` list longer than 100 in parts, with `next-part`; the finding of a member stands at its field; an unknown action type is shown as JSON text.

**Implement** `actionForm(context: ViewContext, segmentIndex: number, actionIndex: number): HTMLElement`, made only of `dom.ts` and `choice-list.ts`. **Gate:** EDITOR.

---

## G5 — The core (sequential)

### T050 — The core's frame

**Files:** `ED/src/core/editor.ts`; new `ED/src/core/context.ts`, `ED/src/core/flows/{open-project,unsaved}.ts` (whole), `ED/src/core/demo-text.ts` (placeholder, T051), `ED/src/core/flows/{files,close,run,voice}.ts` (placeholders, T060 to T063); new `ED/tests/unit/core-frame.test.ts`. **Proves:** SC-011 (its core), SC-012 "Quiet during a run" (its core), SC-022, parts of SC-003 and SC-023.
**Text:** plan 3.8 as a whole, 3.7 "When it is read", 6; corrections 3 and 4.

**Test first.** `core-frame.test.ts`: the order of the five checks (a message that breaks two is refused by the first); `hello` gives the whole state; the output of a command goes out once in full at its start and end and as `outputAdded` in between; `locks` has a value for every `ActionId`; a reading of the states that is asked for during another one starts exactly one more; a flow that throws sets `notice` and the editor
stays usable; `openFile` gets exactly one of the two fixed paths; one question at a time, a second waits; an answer to another number is refused; the 0-timer rule (no `setTimeout` or `setInterval` in `ED/src/core/`).

**Implement.**
- `context.ts`: `WindowPort`, `EditorOptions`, `Editor`, and `Core`: what a flow may use (the state and `update`, `ask`, `runCommand(name, argv)` with the steps after its end, `readStates`, the open project with its last `ProjectReading`, the `DemoText` interface, kept choices, settings, the guarded function for work outside `handle`). One flow = `(core: Core, request: …) => Promise<Reply>`. It is frozen after this task.
- `editor.ts`: `createEditor`; `handle` with the five checks in the plan's order and **the table of messages that pass, as data**; what needs no flow file: `hello`, `command` except `init`, `pause`, `continue`, `stop`, `copy output`, `open-video`, `answer`; the readings; `windowFocused`, `closeAsked`, `secondStart`, `reportProblem`.
- `flows/open-project.ts`: `choose project` and `open-known-project`, also a project that is not in the known list; `flows/unsaved.ts`: `askUnsaved(core)` with the three answers, "save" through `DemoText.save`.
- During a `run`, from its start to the end of its process, no function of `WindowPort` but `send` is called.

**Verify:** `core-frame.test.ts` green. The notes list which cases of T044 to T048 are green now. **Gate:** EDITOR, with the expected reds.

### T051 — The demo text in the core

**Files:** `ED/src/core/demo-text.ts`; new `ED/tests/unit/core-text.test.ts`. **Proves:** SC-006 (report), SC-009 (its core), FR-023 to FR-031. **Text:** plan 3.3 as a whole; 3.2 "Order of messages".

**Test first.** `core-text.test.ts`: an `edit` for another revision is refused; two edits sent directly after each other give one report, for the last text; `move-segment` after a changed `wait` uses the new duration; `currentReport` validates at once; inputs that are missing give the message in place of a report and refuse `move-segment`; a text that is no JSON locks the forms with a sentence, keeps the text view and can be
saved; a save of a file that is no UTF-8 says first that it will be written as UTF-8; `save` runs `validate` afterwards, then the states; "keep my changes" and the next save replaces the outside version; a deleted `demo.json`.

**Implement** the `DemoText` interface of `context.ts`: open, edit, undo, redo, the validation turn with `setImmediate`, `currentReport`, `copy report`, save, the look at outside changes on focus, after a command and before a save. Every write goes through `writeProjectFile`.
**Verify:** `core-text`, `report-copy` and the four base cases of `outside-change` green; the notes bring the list of green cases up to date. **Gate:** EDITOR, with the expected reds.

---

## G6 — Flows and views [P]

A flow task makes the red cases of G4 that it owns green. A view task tests its view with `emptyState()` and `finishedState()`; the page with a real core comes in G7. No task edits `context.ts`, `editor.ts`, `dom.ts` or a file of `shared/`.

### T060 — [P] Files and kept choices

**Files:** `ED/src/core/flows/files.ts`; new `ED/tests/unit/flow-files.test.ts`. **Proves:** SC-013, SC-014, SC-009 "open a demo file", FR-015, FR-016, FR-020. **Text:** the table of choices in plan 3.1 (PD27, PD30); 3.8 flows "another project", "another demo file", "a configuration file".

**Test first:** each row of the table: the dialog, the questions in their order and only when they apply, what is kept or done; a cancelled dialog and "cancel" change nothing; `init` after `new-project` and `module` asks `unsaved`, runs, opens the new project at exit 0 and stays with the old one otherwise; the sidecar is kept with its project; `save-configuration` writes the text as typed and shows the reader's message; the
choices of later phases. **Implement.** **Verify:** `settings`, `configuration-files`, `outside-change` "open a demo file", `leaving` for that way: green.

### T061 — [P] Closing

**Files:** `ED/src/core/flows/close.ts`; new `ED/tests/unit/flow-close.test.ts`. **Proves:** SC-023, FR-032, FR-043. **Text:** plan 3.8 flow "close", "When the command ends while `command-running` is open"; 3.10 "Closing".

**Test first:** nothing open: closed at once; a command without a stop: the editor waits for its end; both questions are asked before anything is done; order: `stop`, end, write, its `validate`, `close`; a refused save leaves the window open; an `edit` that came while a question was open leads to `unsaved`; `closeWanted` is sent by `closeAsked`, and with an open question only `notice`. **Implement.** **Verify:** `leaving` green.

### T062 — [P] Running and repeating

**Files:** `ED/src/core/flows/run.ts`; new `ED/tests/unit/flow-run.test.ts`. **Proves:** SC-004, SC-005, SC-012 "Before the run", FR-042, FR-045, FR-052, FR-053, FR-056. **Text:** plan 3.8 flow "run", PD16, PD17; 3.7.

**Test first:** the argument lists of the four plans and of `re-record`, `re-record-all`, `remove-old-recordings`, `re-assemble`; one question with the sentences that apply, in one fixed order; "Prepare the desktop" is read from `GUIDE.md` when it is shown (a changed copy shows the change); a segment ID that is not in the saved file is refused; a missing host or sidecar path: 0 processes. **Implement.**
**Verify:** `one-segment`, `repeat`, `before-run`, `quiet-run`, `locks`: green, but for the parts that need T063.

### T063 — [P] Voice

**Files:** `ED/src/core/flows/voice.ts`; new `ED/tests/unit/flow-voice.test.ts`. **Proves:** SC-004 (second case), FR-054. **Text:** plan 3.8 flow "voice import"; correction 7.

**Test first:** `import-voice` for a folder with and without `--confirm-text`; one file: `isSafeKey` before anything is made; the folder's name comes from `mkdtemp`; the folder is deleted by its full name in `finally`; the skip is found by the command's own line; the chosen file stays in memory for "accept". **Implement.** **Verify:** `voice-import` green.

### T064 — [P] The page

**Files:** `ED/src/page/{page,start}.ts`, `ED/src/page/{index.html,style.css}`; new `ED/tests/unit/page.test.ts`. **Proves:** FR-006, FR-013, FR-041 (page half), FR-045 (questions inside the page). **Text:** plan 3.9; 3.2 "The pause while typing", "Order of messages".

**Test first,** with a hand-made `PageBridge`: `hello` is sent first; seven views as tabs in the plan's order with the step numbers in their names; an update draws only the parts whose members changed; the focus and the selection return to the control with the same `id`; a field that is being edited is not drawn again; `outputAdded` is added to the output, never drawn anew; one message at a time, the next waits for its `Reply` and takes
the shown revision; a waiting message with a position is dropped after an edit that moved items; a refused `Reply` shows its reason; an open question locks every control but its answers, Pause, Continue, Stop and the copy buttons; `closeWanted` sends the last text edit and then `close`; Ctrl+Z and Ctrl+Y; the output, its end and its meaning are visible in every view; a report for another revision is never shown as the current one.

**Implement.** The page's timer (250 ms) is taken from `document.defaultView`. `style.css`: no remote address, no state by colour alone, visible focus, readable at 100 to 200 % text size.

### T065 — [P] Views "Plugin" and "Author"

**Files:** `ED/src/page/views/{plugin,author}.ts`; new `ED/tests/unit/view-plugin.test.ts`. **Proves:** FR-010 (steps 1 to 4), FR-014 to FR-016.

**Test first:** each control sends its message (plan 3.5: `init`, `metadata`, `export-pack` and the choices; the later rows of `start.md` such as "Add a sound file" and "Compare with the earlier plugin data"); chosen paths are shown, a missing one with the word "missing"; known projects as a list; both configuration files with their text, the reader's message and "choose a file"; the reason of a lock stands beside the control; "Author" shows the
texts of `steps.ts` and "Open a demo file", and offers no way to make a demo file. **Implement.**

### T066 — [P] View "Demo file"

**Files:** `ED/src/page/views/demo-file.ts`; new `ED/tests/unit/view-demo-file.test.ts`. **Proves:** FR-021 to FR-023, FR-026 to FR-029 (page), FR-031. **Text:** plan 3.9 "A finding", 3.2 "`text`".

**Test first:** the outline form (title, target duration; title, purpose, start time; move, remove), the actions through `actionForm`, adding one by its type, the narration (text, delivery notes); each sends the `edit` of plan 3.2; the review: title, purpose and duration of every segment of the outline, then every review flag, then every finding, and `omittedFindings` when there are any; a finding opens the field of its member, else the text view with the
nearest member selected; the text view sends the changed range in LF form; it stays open while the forms are locked, and the reason is shown; a message in place of a report; "Save" is locked without a change; "Copy report" and "Validate" with their reasons. **Implement.** When one file would pass about 500 lines, its parts go into further functions of this file, not into new modules (`PAGE_FILES` is frozen).

### T067 — [P] Views "Run", "Voice" and "Video"

**Files:** `ED/src/page/views/{run,voice,video}.ts`; new `ED/tests/unit/view-run-voice-video.test.ts`. **Proves:** FR-010 (steps 7 to 10), FR-017, FR-029 (page).

**Test first:** "Start", segment boxes, "Resume", "Trial without recording" give the four plans; a missing `run-configuration.json` is said before the start; writing the script; importing a folder; a skipped voice with "Accept this recording"; preview and export, opening each video; later rows ("Destination", "Check the finished video", "Compare with another project"); every lock with its reason. **Implement.**

### T068 — [P] View "Segments"

**Files:** `ED/src/page/views/segments.ts`; new `ED/tests/unit/view-segments.test.ts`. **Proves:** FR-050 to FR-053, FR-056 (page).

**Test first:** each row with its four artifacts, the reason, the voice's fit and the `advice`, every state as a word; "the video is out of date because of this segment"; the project's lines; the recordings of removed segments with their IDs, their lines and the sentence of plan 3.7; both "not checked" texts above the table with the words of `status`; exactly the offered actions are there; "everything is current" when `allCurrent`, and not
otherwise; no table without a project; "Show the state as text". **Implement.**

**Gate of G6:** ORCH, EDITOR. No expected red is left. No placeholder is left below `ED/src/`.

---

## G7 — The page with a real core, quiet group, guide [P]

The code is there, so each case is shown to fail once with a planted wrong input or a planted defect in a copy (rule 12). A defect in `ED/src/` goes into the notes with the failing case; the gate's fixer repairs it.

### T070 — [P] Every command from the page

**Files:** new `ED/tests/unit/page-commands.test.ts`. **Proves:** SC-002 (second half). One case per row of `COMMAND_TABLE` and per option with a place, made from the table: the control of its `ActionId` is used in the page of a bench (`page: true`), the dialogs are answered, and the argument list of `starts` is the expected one. A row without a case fails.

### T071 — [P] Every form from the page

**Files:** new `ED/tests/unit/page-forms.test.ts`. **Proves:** SC-008 (page), SC-006 "review view", FR-021, FR-022. One case per field of FR-022 as plan 9.2 row 008 lists them: the control is used as a user does it, the text is saved, and the parsed `demo.json` differs in exactly that. "Review view" for a `flagged.json` and a `reject.json`. A text that is no JSON: typed, saved, repaired. Undo and redo from both views.

### T072 — [P] Findings and suggestions

**Files:** new `ED/tests/unit/{finding-place,suggestions}.test.ts`. **Proves:** SC-006 (last sentence), SC-024, FR-026, FR-033. Every finding of the demo files of SC-006 leads to its member, or to the nearest existing one; for each member of `CATALOG_FIELDS`: part of a name of the project's snapshot offers the matching names of the right list and none of another; a free text is kept as typed; without a current snapshot nothing is offered and text is accepted.

### T073 — [P] Segments and foreign text

**Files:** new `ED/tests/unit/{page-segments,page-text}.test.ts`. **Proves:** SC-005 (page), SC-012 "Text stays text", FR-007. `page-segments`: "advice" (equal to the line that `status`, or `preview` for a removed segment, prints), "not checked" (both texts), "everything is current" absent there. `page-text`: for each place that shows a text of a demo file, a report, a command, a path or a system message: a text with HTML and script tags; the
place's text equals the input, and the page has as many elements as with a harmless text. The places are listed from the types of `views.ts`; a text member without a case fails.

### T074 — [P] Keyboard and labels

**Files:** new `ED/tests/unit/keyboard.test.ts`. **Proves:** SC-016, FR-006. All states of plan 9.2 row 016, each made with a bench or with a state of `states.ts`. For every enabled control: focus by itself or `tabindex="0"`, not taken out of the Tab order, a name that is not empty, `press` does what `click` does (the message sent is equal). Every state cell has a word. At the end every name of `CONTROL_NAMES` was seen enabled at least once; one that was not
fails with its name.

### T075 — [P] The sources

**Files:** new `ED/tests/unit/sources.test.ts`. **Proves:** SC-012 (sources), SC-022 (no port), FR-004, PD28. **Text:** plan 3.9 "Not used", 9.2 row 012. Each rule is called first on a planted text, then on `ED/src/` with comments removed; a rule that has nothing to look at fails: the unused things of rule 11; `sendInputEvent`, `capturePage`, `desktopCapturer`; `listen(`; exactly one `.show(`; `electron` imported at run time only by `main.ts`; `installGuards` as its first
statement; no maker of controls but `dom.ts`; no import that leaves `shared/` and `page/`; no `process.exit` in `command/`; no `kill(` and no timer in `core/`; no name of a test file.

### T076 — [P] The quiet group (written; its bars are judged in T081)

**Files:** new `ED/tests/quiet/{validation-speed,stop-and-close}.test.ts`. **Proves:** SC-007, SC-010, SC-011 "output while it runs". **Text:** the SC rows with every bullet; plan 9.2 rows 007, 010, 011.

- `validation-speed.test.ts` "[wallclock] 20 edits": the accepted file and the snapshot of `specs/krate-demo/trials/2026-12-25-profundum-phase16-1/`, copied into the temporary folder; from `handle` to the `send` with the finished report; each at most 1000 ms, the first edit included; the largest and the median reading are printed.
- `stop-and-close.test.ts`, each case with `[wallclock]` and the entry `fake-entry.ts`: pause and continue; stop during `run`, `preview`, `export`; early stop for each of the three; closing during a `run` with "no" and with "yes"; closing during `import-voice`; killed editor (`editor-child.ts`), within 30 s, time printed; killed command, then the next one succeeds; "output while it runs" with two segments. Every wait is on an event or on a state that is looked
  up again, with the test's own limit; every noted process ID is gone at the end; a process that a failed case leaves behind is ended by its noted ID in the case's cleanup.

The task runs each file once alone to show that it works, and quotes the readings as not judged. **Gate:** EDITOR.

### T077 — [P] The hidden start (written, not run)

**Files:** new `ED/tests/window/{hidden-start.test,hidden-main}.ts`. **Proves:** SC-012 with the real program, FR-002, FR-003, SC-022. **Text:** plan 9.2 "Opt-in, window", each clause.

Opt-in and off by default: `npm run test:window` only. It throws at collection, with the command to run, when the Electron program or a current page build is missing. `hidden-main.ts` uses the shipped `shell.ts`, `guards.ts` and `window-options.ts`, with a window that is never shown and a counter in place of `dialog.showErrorBox`. The settings and browser data go below the test's temporary folder. A foreign address is one of the reserved name `.invalid`, so
nothing leaves the computer even when the filter fails. The task runs typecheck and eslint and starts nothing; T080 does. **Gate:** EDITOR (typecheck, lint).

### T078 — [P] The guide

**Files:** `GUIDE.md`, `tests/unit/guide-doc.test.ts` (one new row and the case for the ten steps). **Proves:** SC-017 (guide), FR-001, FR-064. **Text:** plan 11 step 11.

**Test first:** the row `The graphical editor` with its five subjects: `krate-demo-editor.cmd`, the names of the seven parts of the window with their steps, "Stop", what happens when the window is closed, `Krate Demo Editor` and `editor-settings.json`; and "each of the ten steps is named with its part of the window". Red: the section is missing.
**Write** the section, one table for the ten steps; in "Build once" the lines `npm ci`, `npx install-electron --no` and `npm run build` in `apps/krate-demo/editor`, with the size of the download and the note that it stays in the user's cache folder; nothing is installed. The command descriptions stay, and so does "Prepare the desktop". Plain English, no plugin name.
**Verify:** the whole `guide-doc.test.ts`; `steps.test.ts` of T025. **Gate:** ORCH.

---

## G8 — The runs that need care, red to green (sequential)

### T080 — `npm run test:window`

**Files:** new `EV/records/test-window.md`; fixes only in `ED/src/window/**`, `ED/tests/window/**` (defects of a test only) and the unit test that pins a corrected value. **Proves:** SC-012, SC-022 and FR-002 with the real program.

1. In `ED/`, with `electron_config_cache` set to a folder in the task's scratch folder: `npx install-electron --no`; `npm run build`. A gate that ran `npm ci` in between has removed the program: install it again from the same cache.
2. `npm run test:window`, output to a log. No window may appear; no tool call takes longer than 270 s.
3. Show that it can fail: three planted defects (the policy header left out, `window.open` allowed, the guard for a broken pipe left out), each reverted.
4. A red is fixed at its cause, first in the unit test that pins it. A further scheme privilege is added only when the modules do not load without it, with its reason; never `bypassCSP`.
5. The first start again as the plan measured it (1.1, row 3): an empty profile, hidden, about 24 s, with `startTreeSampler` of `EV/lane-common.mjs`: 0 TCP connections and UDP endpoints that are not loopback and 0 listening ports in `electron.exe`. A hit is **blocked** with the address.
6. `test-window.md`: versions, date, the summary line, the three planted reds, the samples and their largest gap. The scratch folder, the cache included, is deleted by its full name.

The download needs the network once. When it is not possible: `blocked`. **Gate:** EDITOR.

### T081 — The quiet group, judged

**Files:** new `EV/records/quiet-group.md`; fixes only in `ED/src/{core,command}/**`, `ED/tests/quiet/**` and `ED/tests/helpers/process/**` (defects of a test only). **Proves:** SC-007, SC-010, SC-011 "output while it runs".

1. Nothing else runs on the machine. `npm run test:quiet`, detached, output to a log.
2. SC-007: the largest of the 20 readings is at most 600 ms. SC-010 "Killed editor": at most 18 s. Above that, the cause is found and removed; no bar, file or workload changes.
3. Three planted defects show that it can fail: the early stop delivered inside `on`; the command process not detached; `disconnect` ignored. Each reverted.
4. `quiet-group.md`: date, the readings, the time of each case, the planted reds, and `Get-Process` for the noted names before and after (no fake process left).

A result that only a changed bar could satisfy is **blocked**, with the numbers. **Gate:** EDITOR.

---

## G9 — Integration (sequential, last group)

### T090 — CI

**Files:** `.github/workflows/demo-ci.yml` (job `orchestrator-windows`); `ED/tests/unit/package.test.ts` (one case). **Proves:** SC-020 (written), FR-063. Written, **not pushed**. **Text:** plan 8.3.

**Test first:** "the CI job runs the editor": the job has, in this order and after the application's steps, `npm ci (editor)`, `editor typecheck`, `editor lint`, `editor page build`, `editor vitest`, `editor quiet group`; "no-ai check" and "plugin-names check" come after the page build; no step holds `install-electron` or `test:window`.
**Implement:** each step prints exactly one `::notice` or `::error`, as the present ones; `editor vitest` and `editor quiet group` with the count check of the step "vitest" (at least one test, none skipped); the quiet group alone, after everything else of the editor. `native-windows`, the path filter and the setup steps do not change.
**Verify:** TOOLING. **Gate:** TOOLING, EDITOR.

### T091 — Repository lints and the audit

**Files:** new `EV/test-edits.md`.

1. From the repository root, last line quoted: `node tools/lint-serial-test-runs.js`, `node tools/lint-test-scope.js`, `node tools/lint-tidy-scope.js`, `node tools/lint-gate-mirrors-ci.js`, both lints of the demo with `--self-test` and without, `node tools/lint-demo-no-ai.js --root specs/krate-demo-phase24/evidence`. No C++ and no plugin changed, so `lint-odr.js` and the plugin lints are not reached.
2. The count of files that both checks read, against the lines in `start.md`: it rose by the editor's files (SC-015); both numbers for `compliance.md`.
3. The result of the no-AI check before `npm run build` (without `dist/`) and after it: equal.
4. `test-edits.md`: one row `| File | Added | Removed | Reason |` for each file below `tests/` and `contracts/` that exists at the phase base and changed. Only `guide-doc.test.ts`, `workflow-chain.test.ts` and `workflow-chain.ts` may be there, the two tests with 0 removed assertions; anything else is `blocked`.
5. `not implemented yet (T` is nowhere below `ED/src/`. Every step of T090 is read, and each new test file is named with the step that reaches it.

**Gate:** none of its own.

### T092 — `lanes.md` and PENDING-CI

**Files:** new `EV/lanes.md`. **Text:** plan 10; spec "Lanes that need the user"; form: `P16/lanes.md`.

One entry per lane in the order B24, E24, CI24: SC IDs, why it is a lane, who runs it, **what the user does first**, the exact command from the repository root, exit codes, the record, pass, on a red, what restarts it.

| Lane | SC | First | Command | Record |
|---|---|---|---|---|
| B24 | input of E24 | code committed; nothing else running. Both install switches are OFF: nothing is installed, no plugin has to be unloaded | `node specs/krate-demo-phase24/evidence/lane-b24.mjs` | `records/lane-b24/{result.json, build.log, warnings.log}` |
| E24 | SC-019 | "Build once" for the editor: `npm ci`, `npx install-electron --no`, `npm run build` in `apps/krate-demo/editor`. **The user** unlocks the desktop, turns notifications off, closes the video player and has the voice files of Phase 16 at hand | `node specs/krate-demo-phase24/evidence/lane-e24.mjs start`; at the step "mark", in a second terminal, `… lane-e24.mjs mark`; after closing `… lane-e24.mjs check --answers yes,yes,yes,yes,yes,yes,yes --note "<text>"`, with the user's own answers | `records/lane-e24/result.json` |
| CI24 | SC-020 | **the user** opens the roadmap's one pull request | none | the run's address in `compliance.md` |

The file also has:
- the fifteen steps and the seven questions of E24 word for word; the accepted demo file, the run configuration and the voice files by where they lie; that mouse and keyboard stay alone during the recording; that a video player that opens a port fails the check, so it is closed or another one is used;
- that E24 records the desktop in real time and shows the real plugin, loaded from `build/krate-demo-probes/VST3/Release/` by its path; that the working folder below `F:/tmp/krate-demo-phase24/` is kept until the record is committed;
- the time that reading the states takes in E24's project, as a number for `compliance.md` (plan 12);
- **agent-run, in no gate and not in CI:** `npm run test:window`, repeated by the main loop only when `ED/src/window/` changed after T080;
- **not needed,** with the spec's reasons: pluginval, `tools/gen-screenshots.js`, clang-tidy, the CPU lane, an authoring trial, new voice files;
- **PENDING-CI:** SC-020. `demo-ci.yml` on the roadmap's one pull request into `main`: job `orchestrator-windows` with the six editor steps, "contract tests", "no-ai self-test", "no-ai check", "plugin-names check"; job `native-windows` green without a change. The path filter does not see a change that is only below `specs/`.

**Verify:** `node tools/lint-serial-test-runs.js` and `node tools/lint-test-scope.js` stay green. **Gate:** none of its own.

### T093 — Closing checks

**Files:** new `EV/records/closing.md`. No source change; a red is fixed by the closing gate's fixer in the file that owns it.

Run and quote the last line of each:
1. EVID, all scripts: `node --test "specs/krate-demo-phase24/evidence/*.test.mjs"`, 0 skipped.
2. `node specs/krate-demo-phase24/evidence/check-paths.mjs` (SC-018). `git diff --name-only <phase base>` with the untracked files lies in the tasks' **Files** lines; what `start.md` names as changed before is named apart.
3. The application's `package-lock.json`, `dependencies` and `devDependencies` are those of the phase base. The new files hold no user name, no machine name and no path of a user folder.
4. **For SC-026,** ready to be copied into `compliance.md`: the table of `start.md` with the seven phases; each new command and option with its place, and SC-002's result against today's `usage.ts`.
5. **For SC-007 and SC-010** the readings of `quiet-group.md`; for SC-012 the summary line of `test-window.md`.
6. **PENDING-CI:** SC-020, copied from `lanes.md`. **Deferred lanes, run by no agent:** B24, E24, each with its command.
7. The agents' scratch folders below `F:/tmp/krate-demo-phase24/` are gone, each deleted by the task that made it. No other folder below `F:/tmp` was touched. No `electron.exe` and no fake process runs.

**Gate:** the closing gate. Expected reds: none.

---

## Notes for the comply step

- Until the lanes have run, SC-019 is `pending-lane` and SC-020 is `pending-ci`. The tests of `lane-e24.mjs` prove the script's rules, not the lane's claim.
- FR-001 (nothing in the registry), FR-002 (no traffic over a whole session), FR-006 (the real Tab key) and FR-045 (a video without another window) are complete only with E24. The gate proves their other halves.
- The quiet group and `test:window` are read from `EV/records/`. They run again only when `ED/src/core/`, `ED/src/command/` or `ED/src/window/` changed after T080 and T081. The quiet group is also in the closing gate.
- The spec's own additions FR-006, FR-031 and FR-053 and the two bars (1000 ms, 30 s) stay proposals that the user can strike. Each can go without a change to the others: T074; the undo cases of T040, T066 and T071; `re-record-all` in T011, T027, T062, T068 and T045.
- The reviewer reads `start.md` against the tree: a command or option that came in after T001 fails `command-table.test.ts`.
