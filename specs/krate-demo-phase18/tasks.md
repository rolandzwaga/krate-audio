# Tasks: Krate Demo Phase 18, Second Plugin Onboarding (Seraphis)

**Spec:** `specs/krate-demo-phase18/spec.md` (DS1 to DS10, FR-001 to FR-037 with FR-024a, FR-025a, FR-026a, FR-034a, SC-001 to SC-025 with SC-012a, E1 to E8).
**Plan:** `specs/krate-demo-phase18/plan.md` (0 precondition and spec corrections, 3 modules, 4 contracts, 5 errors, 7 tests, 8 integration and order, 10 lanes,
11 safety, 12 K1 to K15, 13 PD1 to PD12).
**Roadmap:** `specs/Krate-demo-roadmap.md`, Phase 18 (:1752-1787).
**Date:** 2026-12-26. **Branch:** `feat/krate-demo`. HEAD at writing: `92f9248fb`.
**Status:** DRAFT task list. Nothing is implemented, built or run. **Platform:** Windows only.

---

## How to read this file

- Groups run in order. A group marked **[P]** runs its tasks at the same time. Each of its tasks creates new files, or edits an existing file that is no
  barrel, index, configuration, schema, shared test or workflow file and that no other task of the group touches. File lists are pairwise disjoint within a [P]
  group. This is the reading of [P] that Phases 12 and 14 to 16 used (`specs/krate-demo-phase16/tasks.md:19-21`).
- **Every edit of a shared file is in a sequential group:** the three contract schemas, the contract tests, `src/metadata/types.ts`,
  `tests/unit/interfaces.test.ts` and the member declarations in G2; `.gitattributes` and `demo-ci.yml` in G5; Phase 10's spec and the run-configuration schema in G7.
- Each task is the executor's binding instruction. Where it names a section of `plan.md`, a PD or an SC row, **that text binds the task as if copied here**, as
  amended by "Corrections to the plan". Every clause of an SC row that a task proves is an assertion.
- **Canonical order: failing test → implement → zero warnings → tests pass.** This phase has no probe task under `apps/krate-demo/probes/`, so there is no exemption.
- Short names, as in the plan. Paths without a prefix are below `apps/krate-demo/`. `EV/` = `specs/krate-demo-phase18/evidence/`, `P16/` =
  `specs/krate-demo-phase16/evidence/`, `<S>` = `EV/acceptance-seraphis.json`, `<P>` = `P16/acceptance-profundum.json`. In a command the path is written out.
- **No demo-file schema change.** `FORMAT.md`, `AUTHORING.md` and the rule texts change together in one task (T040), and one commit takes them (SC-024).
- **No C++ file, no `editor.uidesc`, no new test executable, no npm package**, so no ODR search, XSLT, CMake, scan-root or tidy-script change (plan 8.2).
  A task that finds it needs one STOPS AND SURFACES.
- Never commit, never push, never trigger CI. The main loop commits; the user opens the one roadmap pull request.

### Preconditions the main loop meets before the build stage

1. Phase 17's lane W17 has passed, its records are committed, and Phase 17 is closed (a COMPLETE status line in the roadmap). No commit of this phase is
   made before that (FR-035).
2. **Phase 17 is closed without the workflow's cleanup step** (plan 0.1). `node tools/clean-test-output.js --apply` would delete the phase tree and the
   trial's project. Two things are due: now, one line in `specs/krate-demo-phase17/evidence/lanes.md`, "Rules shared by the lanes"; before Phase 17's `verify`
   stage, the switch `args.keep_output` in the workflow.
3. Spec, plan and this file are committed after W17's records.
4. `apps/krate-demo/node_modules` exists.
5. No two phase workflows run in this working tree at the same time.

### Dispatch instructions (read before converting this file into groups)

- **`native_targets`:** `[]`. **`test_targets`:** `[]`. **`plugins_touched`:** `["seraphis"]` (a data file only). No `gate_prefix`, no `build_tree`.
- **`parallel=true`:** G3, G4, G8, G9. **Sequential:** G1, G2, G5, G6, G7, G10.
- **Gate per group:** G1: none. G2: ORCH. G3: ORCH; NATIVE is chosen because of a file below `plugins/`, has no C++ target and runs the plugin lints only. G4: ORCH (and
  the plugin lints if T041 corrected the sidecar). G5: ORCH, TOOLING. G6: none. G7: ORCH. G8, G9: ORCH. G10: closing gate, all lanes; clang-tidy reports "no C++ changed".
- **No gate lane reaches files under `specs/`.** A task that writes or changes an evidence script runs lane EVID itself and quotes the last lines. T053 and T101 run all of
  them together.
- **Planned stops** (the task returns `blocked`): T001 (Phase 17 is not closed, or a folder is missing) and T060 (the lanes of half A). Both only look at files. **Resume so that the
  task runs again:** the main loop adds one dated line at the end of the task's section, then starts the stage with `resumeFromRunId`, `args.retry_tasks: ["T060"]`
  and `args.retry_epochs: {"G6": 2}` (for T001: `"T001"` and `"G1"`). `args.unblock` would count the old `blocked` answer as done without looking again.
- Any task also stops when it needs a frozen signature changed, an assertion removed, a path outside rule 1, or a ruling that neither spec nor plan holds.

### Rules every task obeys (a task that breaks one is defective)

1. **Scope fence.** Only these paths change:
   - `contracts/plugin-metadata/{sidecar,authoring-view}.schema.json` and `contracts/catalog/catalog.schema.json` with their fixtures and tests;
   - `src/metadata/{types,sidecar,presentation-refusal,presentation-check,generate,diff}.ts`;
     `src/validator/{presentation-state,presentation-walk,semantic-host,rules,tables}.ts`; `src/authoring/{catalog,complete}.ts`;
     `src/engine/{compile,segment,presentation-tracker}.ts`; `authoring/{FORMAT,AUTHORING}.md`; new `authoring/examples/seraphis/*`;
   - only in G7 and only with `decision.remedy`: `src/engine/{segment,pieces}.ts`, `src/capture/{types,verify,controller}.ts`,
     `contracts/execution/run-configuration.schema.json` (`$comment` only), `specs/krate-demo-phase10/spec.md` (two dated lines);
   - the test files of plan 7.3 and the new ones this file names; `plugins/seraphis/demo/metadata.json`;
   - `P16/trial-rules.mjs` with its test; `specs/krate-demo-phase18/**`; `.gitattributes`; `.github/workflows/demo-ci.yml`.

   **Never:** any other file below `plugins/`, `dsp/`; `contracts/{demo-file,host-protocol,presentation}/`, `src/cli/`, `src/project/`, `host/`, `fixture-plugin/`, `patterns/`,
   `package.json`, `package-lock.json`, `tsconfig.json`, the lint and vitest configurations; `authoring/examples/profundum/`; any other file of another phase's folder; `tools/`; `.claude/`;
   any `CLAUDE.md`.
2. **Never the user's real setup.** Tests run on the fixture plugin's files, on invented plugins and on committed snapshots, in a temporary folder of their own. No test in a gate starts a
   host, a plugin, FFmpeg, a window or the network, or reads a system plug-in folder, `ProgramData` or the user's settings. The one test that needs a real host lies in
   `tests/host-real/` and is opt-in: it runs only by `npm run test:host -- <file>`, and `npm test` does not see it.
3. **Never a lane of the main loop** ("Lanes" below). The task writes the script, tests its rules on planted data, and returns done with the note "deferred to the main loop at close: run
   `<script>`". The same for any measurement longer than about five minutes.
4. **Test edits.** No assertion is dropped, loosened or skipped. When a task removes or changes a line of a test file that exists at the phase base, it adds a row to `EV/test-edits.md`
   (T010 creates it; T040 adds the second set). A task that would need any other removed line stops.
5. **Exceptions first.** A change of a shared contract, a format text or general code that this file does not name gets its E or G entry in `EV/exceptions.md` **before** the change
   (FR-030, FR-034). One that touches `host/src/` or `plugins/shared/src/presentation/` needs the user, so the task stops.
6. **No special case.** No plugin name and no element identifier of a real plugin in `src/`, `contracts/`, `FORMAT.md`, `AUTHORING.md`, `lane-m18.mjs`, `lane-h18.mjs` or
   `EV/lane-common.mjs`. Texts use `example_synth`.
7. **Identifiers only.** No rectangle, coordinate or tag number in the sidecar, the relation, an example or a record. Nothing generates input.
8. **Evidence scripts:** ES modules for Node 24, built-ins only (and the application's modules through `loadApp`), nothing runs on import (`import.meta.main`), no stdin, no socket. Each exports its
   pure functions and `main(argv, seams)`. Exit 0 = passed, 1 = a check failed or a judgement is open, 2 = usage or a failed precondition with nothing started; the last line names the
   check. Tests: `fs.mkdtempSync`, that folder deleted by its full name, no wildcard.
9. **What a [P] task may run,** from `apps/krate-demo`: `npx tsc --noEmit -p tsconfig.json` (it judges only its own files), `npx eslint --max-warnings 0 <own files>`,
   `npx vitest run <own tests>`; and lane EVID on its own scripts. The full suite is the gate's work.
10. **Red first.** Each new case is run before the implementation and its red is quoted in the notes. Where the code is there already (T082, T083), the task shows the red with
    a planted wrong input and says so.
11. **Private data.** No file holds a user name, a machine name or the path of a voice folder. Voice files are AI-generated: a file says "the voice files" and names no person as their speaker.
12. **Scratch** is a new folder of the task's own below `F:/tmp/krate-demo-phase18/`, deleted by its full name. `F:/tmp/krate-demo-phase16/` is never touched.
    `node tools/clean-test-output.js --apply` never runs.
13. **Zero warnings.** No AI, no speech service, no MCP server, no network call in any file of this phase.
14. **Half B looks for its inputs.** Every task of G7 to G9 first looks at `EV/records/onsets.json` and at the committed `tests/fixtures/demo-files/seraphis/plugin-metadata.json`, and returns
    `blocked` when one is missing. The paragraph below the heading of G9 is part of each task of that group.

### Lanes (referenced by every task)

- **ORCH**, from `apps/krate-demo`: `npm run typecheck`, `npm run lint`, `npm test`, `npm run test:contracts`, `npm run check:no-ai`, `npm run check:plugin-names`.
- **EVID**, run by the task itself from the repository root: `node --check <script>` and `node --test <its .test.mjs>`; all: `node --test "specs/krate-demo-phase18/evidence/*.test.mjs"` and
  `node --test specs/krate-demo-phase16/evidence/trial-rules.test.mjs`.
- **TOOLING:** a YAML parse, the workflow-text lints and the repository lints named in T053.
- **NATIVE:** nothing to build in this phase; only the plugin lints for the new data file.
- **Main loop or user only:** W18, B18, M18, H18, T18, V18, A18, P18, U18, C18, CI. T052 registers them.

### Corrections to the plan made in this list (binding; every assertion of plan section 7 is kept)

1. **`isPipeline` and `isTestFile` live in `EV/lane-common.mjs`** (T012), not in `pipeline-diff.mjs`. `onboarding-cost.mjs` and `check-phase18.mjs` need them too, and so the scripts can be
   written at the same time. `pipeline-diff.mjs` re-exports both.
2. **`visibleIn`'s third need and `WalkProblem.need` are widened together in T011.** With only the first, `presentation-walk.ts` does not compile between two tasks. The behaviour of the walk stays in T021.
3. **The start task and the stop task are repeated, not unblocked** (dispatch instructions), so that they really look again. Every task of half B still looks at its inputs itself.
4. **The review of the sidecar is a task of its own** (T041), done by another agent than the one that wrote the sidecar (T024).
5. **The two Seraphis tests that read the examples are written before the examples** (G8, then G9). The plan has them the other way round. They are the expected reds after G8.
6. **C18 also runs the evidence tests**, as its first command, and needs 0 skipped cases. `phase18-data.test.mjs` can check the anchors against `manual.html` (SC-002) only after W18, and no gate runs it then.
7. **`check-phase18.mjs` `dataFile` also asks that the `manual` file exists.** `readAcceptanceData` checks the form of the member only (`P16/lane-common.mjs:114-123`).

### Expected reds, by gate

| After | Red and expected | Anything else red |
|---|---|---|
| G1 to G5 | none | a defect |
| the stop T060, until T071 | `phase18-data.test.mjs`, the window case, only when `decision.remedy` is true (the configuration has no `audibleWindowMs` 0 yet). It is T071's failing test and runs in no gate | a defect |
| G7 | none | a defect |
| G8 | `authoring-examples-seraphis.test.ts` and `authoring-pack-seraphis.test.ts`: the example folder does not exist. By an assertion, never as a load error of the file | a defect |
| G9, G10 | none | a defect |

### Dependency overview

```
HALF A
G1      T001 start gate, exceptions.md                                    (planned stop)
G2      T010 types, schemas, pins → T011 view model → T012 lane helpers and data files
G3 [P]  T020 generator · T021 walk · T022 engine · T023 catalog · T024 sidecar · T025 trial rules · T026 host test
        T027 lane M18 · T028 lane H18 · T029 collect · T030 pipeline diff · T031 cost · T032 unchanged outputs
G4 [P]  T040 texts (needs T021, T023) · T041 sidecar review (T024) · T042 check script (T027, T030)
G5      T050 .gitattributes, CI step → T051 test-edit audit → T052 lanes.md, PENDING-CI → T053 checks of half A
G6      T060 look for the lanes' results                                  (planned stop)
        --- main loop: commit; W18, B18, M18; slow presets; commit; B18, snapshot again; commit; resume ---
HALF B
G7      T070 R2: entry and Phase 10 lines → T071 R2: code                 (both only with decision.remedy)
G8 [P]  T080 examples test (red) · T081 pack test (red) · T082 validator test · T083 snapshot test
G9 [P]  T090 ten action examples · T091 eleven presentation examples · T092 two walkthroughs
G10     T100 first rows of the results → T101 closing checks
        --- main loop: commit; H18 → T18 → data file → V18 → A18 + P18 → U18 → C18; the user: CI ---
```

### SC → task map

| SC | Test or red case | Implemented by | Proven by |
|---|---|---|---|
| SC-001, SC-002 | T024; review rows T041, T042 | T024, T041 | ORCH; lane C18 (`sidecarReview`, anchors against `manual.html`) |
| SC-003 | T083 | lane M18 | ORCH after T060 |
| SC-004 | T010 (contracts), T020 | T010, T020 | ORCH |
| SC-005 | T011, T021 | T011, T021 | ORCH |
| SC-006 | T082 | T021, T024 | ORCH after T060 |
| SC-007 | T022 | T022 | ORCH |
| SC-008 | T032 | T032 | EVID; real runs T053, T101, lane C18 |
| SC-009 | T040 | T040 | ORCH |
| SC-010 | T080 | T090 to T092 | ORCH |
| SC-011 | T081 | T023, T090 to T092 | ORCH |
| SC-012 | T012 | T012, T071 | EVID; T18 fills the four trial members |
| SC-012a | T071 | T071 | ORCH, only with `decision.remedy` |
| SC-013 | T025 | T025 | EVID |
| SC-014 | T027 to T032, T042 | the same | EVID |
| SC-015, SC-016 | the lints; typecheck, eslint | every task | ORCH, T053, T101 |
| SC-017, SC-018 | T026; T027, T042 (rules) | T026, T027 | lane M18, C18 |
| SC-019 | T028 (rules) | T022, T092, T028 | lane H18 |
| SC-020 | T042 (rules) | T18 | lanes T18, C18 |
| SC-021, SC-022, SC-023 | P16's own tests | T012 (data) | lanes A18, U18, P18 |
| SC-024 | T042 (rules) | T042, T100 | lane C18 |
| SC-025 | none possible | T050 | PENDING-CI |

**FR → task.** FR-001 to FR-007, FR-012: T024, T041. FR-008: T027, T083. FR-009: T026, T050. FR-010: T010, T020. FR-011: T020. FR-013: T011, T021. FR-014: T022. FR-015: T010, T023. FR-016: T040.
FR-017: T032. FR-018: T025. FR-019, FR-020: T080, T090 to T092. FR-021: T081. FR-022: T012, T050. FR-023: T027. FR-024: T070, T071. FR-024a: T042, the stop. FR-025, FR-025a: T028. FR-026, FR-026a, FR-027:
T042, T052. FR-028, FR-029: T052. FR-030: T001, T042. FR-031: T030, T100. FR-032: T031, T100. FR-033, FR-034a: T042, T100. FR-034: rule 5. FR-035: T001, T042, T060. FR-036: T029. FR-037: T012, T027, T028.

---

# Half A

## G1 — Start (sequential)

### T001 — The start gate and the list of exceptions

**Files:** new `EV/records/start.md`, `EV/exceptions.md`. **Proves:** FR-035's first half, FR-030's start.

1. Look, and run none of the commands named here:
   - `git show HEAD:specs/krate-demo-phase17/evidence/records/lane-w17/result.json` exists and has `passed: true`;
   - in the roadmap at HEAD, the status line below "### Phase 17" starts with `**Status: ✅ COMPLETE`;
   - `F:/tmp/krate-demo-phase16/profundum/trial/1/project/demo.json` exists and has the same SHA-256 as `<P>`'s `demoFile`;
   - `build/krate-demo-probes/CMakeCache.txt` has `KRATE_PRESENTATION_API` ON and `VSTWORK_COPY_TO_VST3_FOLDER` and `VSTWORK_INSTALL_PRESETS` OFF.
2. **Anything missing: return `blocked`** (a planned stop) and write no file. Name what is missing and quote what brings it back: for the trial's project step 1 of "Restarts" in the
   spec; for the tree the configure command of plan 8.5, in full. A wrong switch is named. Both folders missing: the tree comes first.
3. `start.md`: the four findings with file or commit; exactly one line `## Phase base: <40 hex>` with `git rev-parse HEAD`; the untracked and changed files of `git status --porcelain` by name, which stay
   untouched.
4. `exceptions.md`: list 1 with E1 to E8 of FR-030's table and the refinement R1 (what, why every plugin gets it, files of plan 2.2); list 2 for `G1` and on, empty, with the rule of FR-030 above it.
   Frozen table form of both lists, one row per entry, which T042 parses:
   `| ID | What differs | Where it showed | Resolution | Files | Evidence | Status |`. Resolution is `data`, `contract` or `accepted`; Status is `resolved` or `open`. E2 is `open` until M18 has
   measured. E5's resolution is `data` ("none needed"). No R2 entry yet.

**Gate:** none.

---

## G2 — Shared types and helpers (sequential)

### T010 — Types, schemas, fixtures and pins of the relation

**Files:** `src/metadata/types.ts`; `src/authoring/catalog.ts`, `src/validator/tables.ts` (the member declarations only); `contracts/plugin-metadata/{authoring-view,sidecar}.schema.json`;
`contracts/catalog/catalog.schema.json`; `contracts/plugin-metadata/plugin-metadata-contract.test.mjs`; `contracts/catalog/catalog-contract.test.mjs` with new
`contracts/catalog/fixtures/valid/example-catalog-covered.json`, `contracts/catalog/fixtures/invalid/{covered-empty,covered-duplicate}.json` and `index.json` there; `tests/unit/interfaces.test.ts`; new `EV/test-edits.md`.
**Proves:** SC-004's contract half, FR-010, FR-015 (shape). **Text:** plan 3.1, 3.6 (catalog), 4.1.

**Test first.**
1. `plugin-metadata-contract.test.mjs`: `coveredElementsRows()` in the form of `pronunciationRows()` (:199-222), for the three sites sidecar `/coveredElements`, authoring view `/coveredElements`, snapshot
   `/authoring/coveredElements`. Refused, each with its keyword and pointer: no `panelId`, no `elementIds` (`required`), `elementIds: []` (`minItems`), an identifier in the wrong form
   (`pattern`), an unknown member (`additionalProperties`), 65 entries and 65 elements (`maxItems`). `VALID_VARIANTS`: the member absent; 64 entries; **an element listed twice in one entry passes the
   shape** (PD2: the generator names it).
2. `catalog-contract.test.mjs`: the new valid file has an element with `coveredWhileExpanded: ["env.envelope_panel"]`; `covered-empty.json` fails with exactly `minItems`, `covered-duplicate.json` with exactly
   `uniqueItems`. `VALID_FILES` gains the name and `INVALID_COUNT` becomes 44.
3. `interfaces.test.ts:167-169`: `keyof CatalogElement` gains `'coveredWhileExpanded'`. New type cases: `AuthoringView['coveredElements']` and `Sidecar['coveredElements']` are
   `readonly CoveredElements[] | undefined`.

**Implement** plan 3.1 word for word: `CoveredElements`, the optional member in `AuthoringView` and `Sidecar`, the schema member with `$ref` from the sidecar's; `$defs/element.coveredWhileExpanded` of plan 3.6;
`readonly coveredWhileExpanded?: readonly string[]` in `CatalogElement` and in the element type of `AuthoringTables`. No function changes. Schema versions stay 1.

`EV/test-edits.md`, frozen form: `| File | Removed lines | Reason |`, the file from the repository root, the number that `git diff -U0 <phase base>` counts. First row: `interfaces.test.ts` with the number so
far; T011 updates it. Only files below `apps/krate-demo/tests` belong in it.

**Gate:** ORCH.

### T011 — The view model knows the relation

**Files:** `src/validator/presentation-state.ts`; `src/validator/presentation-walk.ts` (only the union `WalkProblem.need` and its comment); `tests/unit/presentation-state.test.ts`;
`tests/unit/interfaces.test.ts`; `EV/test-edits.md`. **Proves:** SC-005's first half, FR-013. **Text:** plan 3.4.

**Test first** in `presentation-state.test.ts`, on the invented plugin of the file, with a relation `{ panelId: <a panel>, elementIds: [<a control>, <a panel or section with a child>] }`, as a table
"element x state → answer":
- elements: a covered one, a child of a covered one, one that is not covered;
- states: panel collapsed; expanded; collapsed again; expanded through a view that starts so; expanded on a tab that is not selected. Exactly the covered element and the child, with a shown expanded panel, give
  `{ ok: false, need: 'collapse_panel', elementId: <panel> }`;
- an element with a hidden tab **and** a covering panel names the tab; one in a collapsed panel names that panel (today's loop first);
- `coveringPanels`: the element's own entry and its ancestors' entries in the relation's order; `[]` for an unknown element, for one that is not covered and without a relation; a panel that the schema does not have is
  dropped;
- `coveredBy` gives the first panel that is expanded and shows, else `undefined`; a relation in which two panels cover each other ends (no recursion);
- `indexSchema(schema)` with one argument answers as before for every element of the file.

`interfaces.test.ts:122` gains `'coveredBy'`, `:133-135` gains `'coveringPanels'`; `test-edits.md` gets the file's new number (three pinned lines in all).

**Implement** `coveringPanels`, the second argument of `indexSchema`, `coveredBy`, the private "shows" loop that `visibleIn` and `coveredBy` share, and the third need. The file still "imports types only" (:3; its
test at :230 stays green). **Frozen from here:** the signatures of plan 3.4.

**Gate:** ORCH.

### T012 — Shared lane helpers, configuration and data files

**Files:** new `EV/lane-common.mjs`, `EV/lane-common.test.mjs`, `EV/phase18-data.test.mjs`, `<S>`, `EV/projects/seraphis/{run-configuration,lane-data}.json`.
**Proves:** SC-012, FR-022, FR-037's data. **Text:** plan 3.8 "Configuration", 3.9 "`EV/lane-common.mjs`", 4.3.

**Test first.** `phase18-data.test.mjs`, the row SC-012 of plan 7.1 in full:
- `readAcceptanceData(<P>)` reads; `<S>` reads with `needsTrial: false`; `demoFile`, `trialRecord`, `segmentEdit`, `narrationEdit` are all null or all filled in, and when filled `<S>` also reads with the default;
- `<S>` has `plugin` `seraphis`, bundle `build/krate-demo-probes/VST3/Release/Seraphis.vst3`, P16's host path, sidecar `plugins/seraphis/demo/metadata.json`, manual URL
  `https://krateaudio.com/seraphis/manual.html` and file `specs/krate-demo-phase18/evidence/projects/seraphis/manual.html`;
- the run configuration reads through the application's `readRunConfiguration`, has no `seedProblem`, and has exactly: 48000, 256, `stereo`; `videoSize` `{ width: 1000, height: 700 }`; `retries` 1; one seed with
  `relativePath` `Krate Audio/Seraphis/update_state.json` and `sessionStartKeys` `['last_check_epoch']`;
- **the window case:** `audibleWindowMs` is absent while `EV/records/onsets.json` is missing or has `decision.remedy: false`, and 0 with `true`;
- `readLaneData` gives the four members of plan 4.3 with their values;
- **the anchor case:** every `documentationSectionIds` entry of the sidecar is an `id` attribute of `manual.html`. While that file or the sidecar is missing, the case is skipped with the reason "W18 has not run".

`lane-common.test.mjs`, on planted data for an invented plugin: `phaseBase18` returns the hash of the one line `## Phase base:` and throws for none, two or a short one; `readLaneData` refuses version 2, an unknown
member, an absolute path, a path with `..`; accepts `coveredHighlight: null`; does not ask that the files exist; `recordsFolder` is the folder beside the data file; `git` clears `GIT_DIR` and its siblings;
`isPipeline` and `isTestFile` follow the spec's "Terms" (a host `CMakeLists.txt`, `eslint.config.mjs`, a lock file, a demo lint, a shared presentation file and `demo-ci.yml` are pipeline source; `tests/`, `fixtures/`, `examples/`,
`fixture-plugin/`, `probes/` and `*.test.*` are test files; a plugin's source is neither).
`requireReady`, one planted defect each, the message naming it: a configuration without a session-start seed; no build record for the plugin; a changed binary; changed build inputs; a record whose host or plugin is not the data
file's; an install switch ON; another host process; a busy machine. With none it returns `{ configuration, build }`.

**Implement** the module of plan 3.9 with corrections 1 above: `export *` from P16's module, `SCRATCH_18`, `phaseBase18`, `readLaneData`, `recordsFolder`, `requireReady(data, seams)`, `git`, `isPipeline`, `isTestFile`. B18's record is
`P16/records/lane-b16-<plugin>/result.json`. P16's `usableConfiguration` and `requireBuild` are not exported and P16 does not change, so the conditions are written here on the application's functions from `loadApp`.
**Frozen from here:** these signatures and the member names of plan 4.2 and 4.3. The text names no plugin of `plugins/` (rule 6); the test asserts that.

**Gate:** EVID.

---

## G3 — Metadata, validator, engine, catalog, sidecar and lane scripts [P]

### T020 [P] — The generator copies and refuses the relation

**Files:** `src/metadata/{sidecar,presentation-refusal,presentation-check,generate,diff}.ts`; `tests/unit/{metadata-sidecar,presentation-check,metadata-presentation,metadata-generate,metadata-diff}.test.ts`.
**Proves:** SC-004, FR-010, FR-011. **Text:** plan 3.2, 3.3, 5.

**Test first.**
- `metadata-sidecar.test.ts`: another order of the entries keeps the hash; another order inside `elementIds` changes it; a sidecar without the member keeps the hash it has today (the pinned form of :154).
- `presentation-check.test.ts`: the seven texts of plan 3.3's table, one case each, with `from: 'sidecar'` and the `elementId`; no relation gives `[]`; a schema that the intake refuses gives only its own problem; a panel declared
  expanded without an `expand` or `open` action is refused as case 4.
- `metadata-presentation.test.ts`: `it.each` over the seven cases: `generate` ends with `sidecar_invalid`, the message has the sidecar's path and the identifier, no snapshot is written. A wrong plugin schema **and** a wrong relation:
  `presentation_schema_invalid`. A plugin without a schema: the snapshot is written without the member.
- `metadata-generate.test.ts`: two orders give the same snapshot bytes, sorted by `panelId`; the table with or without the member x with or without a schema: `report` has the line
  `coveredElements left out: the plugin has no presentation schema` exactly for "with" and "without".
- `metadata-diff.test.ts`: a relation added, removed and changed gives one `covered` line each, by `panelId`; another order gives none; two snapshots without it give no line.

**Implement** plan 3.2 and 3.3. `presentationProblems` keeps its signature with the result type `readonly Problem[]`. The report line is no `warning:`. Every report and hash of today keeps its bytes.

**Gate:** ORCH.

### T021 [P] — The walk and the message

**Files:** `src/validator/{presentation-walk,semantic-host}.ts`; `tests/unit/{presentation-walk,validator-presentation}.test.ts`. **Proves:** SC-005, FR-013. **Text:** plan 3.4.

**Test first** in `presentation-walk.test.ts`, with a relation in which `env.envelope_panel` covers `osc.wave_popup`, `main.voice_scroll`, a planted element outside every tab and a planted tab
(a helper `needsCollapse` beside `needsPanel`). The element outside every tab is needed for the state "on a tab that is not selected": there it is accepted, while the elements of the hidden page name
their tab as today.
- for `osc.wave_popup`, `main.voice_region` (inside a covered element) and an element that is not covered: panel collapsed, expanded by an action, collapsed again, expanded through `entry.panels`, expanded on a tab that is not selected. Exactly
  the covered ones with a shown expanded panel give `{ kind: 'element_unavailable', need: 'collapse_panel', elementId: 'env.envelope_panel' }`; `clear_highlight` is refused too;
- `select` on the covered tab, once with and once without a parent: refused with the panel expanded, accepted with it collapsed; `select_page` of its page the same;
- a tab that is only not selected can still be selected, also below a tab that is not selected (:130 stays);
- `too_many_highlights` still counts a covered highlight; `clear_all_highlights` and a reset are accepted.

`validator-presentation.test.ts`: through `validateDemo`, a planted snapshot with the relation gives one `element_unavailable` with `allowed.values` = the panel and the message
`osc.wave_popup does not show at this point: the open panel env.envelope_panel covers it`; the messages of the other two needs keep their bytes.

**Implement** `selectable` as plan 3.4 prints it, `indexSchema(presentation.schema, input.context.snapshot.authoring.coveredElements)` at `semantic-host.ts:263`, and the message by an exhaustive `switch` on `need`.
`visibleByTabs` and `select_page` need no edit. The rule text in `rules.ts` is T040's.

**Gate:** ORCH.

### T022 [P] — The engine expects no change for a covered highlight

**Files:** `src/engine/{presentation-tracker,compile,segment}.ts` (`compile.ts:348`, `segment.ts:603`: the index call only); `tests/unit/{engine-presentation-tracker,engine-presentation-visible-changes}.test.ts`.
**Proves:** SC-007, FR-014. **Text:** plan 3.5.

**Test first.** `engine-presentation-visible-changes.test.ts`, new `describe('an action that removes a covered highlight')` in the form of :140-180, with a relation planted in the snapshot (`env.envelope_panel` covers `main.voice_scroll`):
- highlight the covered element, `expand`, `clear_all_highlights`: `visibleChanges` has the highlight and the expand and **no** entry for the clear;
- the same with one more highlight on an element that shows: the clear has its entry;
- `reset_presentation_state` with the drawer expanded and only a covered highlight: the reset has its entry;
- the first case with dropped events, so that it goes through `resync`: no entry for the clear;
- an element **inside** the covered one: no entry.

`engine-presentation-tracker.test.ts`: the same decisions at the tracker, and an expanded covering panel with `visible: false` covers nothing. The cases without an entry are quoted red.

**Implement** the last expression of `onlyHiddenHighlightRemoved` (:47) as plan 3.5 prints it, and the two index calls with `authoring.coveredElements`. `segment.ts:263`'s hint stays.

**Gate:** ORCH.

### T023 [P] — `coveredWhileExpanded` in the catalog

**Files:** `src/validator/tables.ts` (`presentationTable`), `src/authoring/catalog.ts`, `src/authoring/complete.ts`; `tests/unit/{catalog-complete,authoring-presentation}.test.ts`.
**Proves:** FR-015. **Text:** plan 3.6 "Catalog", PD4.

**Test first.** `authoring-presentation.test.ts`: a snapshot with two panels that cover one element gives that element both panel IDs in ordinal order; an element inside it has no member; an element that is not covered has no member; the
catalog validates. A snapshot without a relation gives today's catalog byte for byte. `catalog-complete.test.ts`, new rows of `PRESENTATION_PLANTED` over tables with a relation: the member removed, changed and invented each give
exactly `{ list: 'elements', id, kind: 'differs', member: 'coveredWhileExpanded' }`. The count of 22 in `PLANTED` does not change.

**Implement** the filling in `presentationTable`, the pass-through in the catalog, and the member in `elementDifferences` (:139). `indexSchema` in `tables.ts:52` keeps one argument.

**Gate:** ORCH.

### T024 [P] — The Seraphis sidecar

**Files:** new `plugins/seraphis/demo/metadata.json`, `tests/unit/metadata-seraphis-sidecar.test.ts`. **Proves:** SC-001, SC-002, FR-001 to FR-007, FR-012. **Text:** plan 3.8 with its tables.
**Model:** `plugins/profundum/demo/metadata.json`, `tests/unit/metadata-profundum-sidecar.test.ts`.

**Test first.** The rows SC-001 and SC-002 of plan 7.1, clause by clause:
- `readSidecar` gives 0 issues; `plugin.id`, the class ID of `plugins/seraphis/src/plugin_ids.h:36` read from that file; `presetRoot` resolves to `plugins/seraphis/resources/presets`;
- the 107 triples (VST ID, title, ID) equal the rows parsed from the table of Appendix A (`specs/krate-demo-phase13/spec.md:986` on), in both directions; a parsed count other than 107 fails;
- exactly the seven pages of FR-003 with 11, 13, 13, 17, 18, 16 and 10 parameters. Membership equals the parents of the related elements in `plugins/seraphis/tests/data/presentation-schema.r1.txt`; the nine `global.*` and `macro.*` parameters have no
  `page`;
- 42 presets, equal to the files on disk, 7 categories of 6, each with a description and at least one use case;
- `coveredElements` is `drawer` with exactly the six of FR-012;
- `describe('grounding')`: every anchor is one that a small function of the test makes from the headings of `MANUAL.md` by pandoc's rule (plan 3.8, "Anchors"; two pinned examples: `the-drawer-lifeenv-tab`,
  `gravity-air-to-stone-axis-bipolar`); at least one feature for each page and each of the five macros; no feature without a parameter; the six terms of FR-007, and every term occurs in the manual;
  one `it` per fact of FR-006 that finds one hint with all its words: `drawer` with `expand` and `entry.panels`; `drawer` with each of the six elements; `env.stage_one` with `env.release`; `constellation`;
- identifiers are unique across kinds and every reference resolves (Profundum's case at :214).

**Implement.** VST IDs, titles and semantic IDs are copied by a throw-away Node script from Appendix A into the scratch folder's draft; the script is not kept. Descriptions, features, presets, hints and use cases are written by hand from
FR-005's sources only. Preset facts come from `MANUAL.md:401-467` and `tools/seraphis_preset_defs.h`; nothing is guessed from a name.
**Limits of the schema:** a description at most 512 characters, a name or title 64, an identifier list 64. Keep each preset description at or below 440 characters, so that the sentence for a slow preset (plan 3.8) still fits; the test asserts 440
plus that sentence. The hint with the six covered elements must fit 512. The drawer page descriptions say that the page is in `drawer`.

**Gate:** ORCH, and the plugin lints of NATIVE.

### T025 [P] — P16's trial rules use the relation

**Files:** `P16/trial-rules.mjs` (line 169 only), `P16/trial-rules.test.mjs`. **Proves:** SC-013, FR-018.

**Test first:** one new case on `snapshotWithControls()` with a planted `authoring.coveredElements`, in which the fixture's panel `controls.tone_panel` covers `controls.bypass_control`: a visible change of
`output.bypass` is counted with the panel collapsed and not counted with it expanded. It is red before the
change. All earlier cases pass unchanged.

**Implement:** `app.indexSchema(presentation.schema, snapshot.authoring.coveredElements)`. Nothing else in Phase 16's folder changes; `node --test specs/krate-demo-phase16/evidence/acceptance.test.mjs` and
`trial.test.mjs` stay green.

**Gate:** EVID.

### T026 [P] — The opt-in host test

**Files:** new `tests/host-real/metadata-seraphis.test.ts`. **Proves:** SC-017's script half, FR-009. **Text:** plan 7.5. **Model:** `tests/host-real/metadata-profundum.test.ts`.

The case asserts: 107 parameters, 42 presets, 245 elements, no warning and no drift finding; the snapshot equals `tests/fixtures/demo-files/seraphis/plugin-metadata.json` after `build`, `generatedBy` and the machine's paths are taken out of
both; the update-check seed lies in the session's own settings folder. It refuses a bundle path that is not below the repository's `build/`.

**Red and checks that an agent may run:** typecheck and eslint; `npm run test:host -- tests/host-real/metadata-seraphis.test.ts` **without** the two variables fails and names the missing one; `npx vitest list` of the
default configuration does not show the file. **The real run is lane M18 and CI:** notes say "deferred to the main loop at close: run `lane-m18.mjs`".

**Gate:** ORCH (typecheck, lint).

### T027 [P] — Lane M18: snapshot and onsets

**Files:** new `EV/lane-m18.mjs`, `EV/lane-m18.test.mjs`. **Proves:** SC-014's M18 rows, FR-008, FR-023, FR-024 (decision), FR-037. **Text:** plan 3.9 "`lane-m18.mjs`", 4.2, 7.4.

**Test first,** with planted data for an invented plugin:
- `rowOf` through the application's real `analyseWav` on WAVs the test writes: the six rows of SC-014's table (5 s at 48 kHz), values exact; the missing and the unreadable WAV give no row, the name of the preset and exit 1;
- `decide`: 42 pass and the default passes (no remedy), 38 (no remedy), 37 (remedy), 42 with a failing default (remedy); with a remedy, 37 that pass `passesPerSegment` (stop) and a default that fails it (stop). `needed` is 38 for 42 presets.
  `slow`: with 38 of 42 the four others, although they pass `passesPerSegment`; with 37 only the one that fails `passesPerSegment`;
- the order of one sound through a scripted `openHostSession`: open, `loadPreset` (not for the default sound), `configure`, `start`, wait 1 s of samples, one `uploadSchedule` with the note of plan 3.9, wait to `firstSample` + 5.1 s, `stop`, `shutdown`.
  When `loadPreset` throws: `abort` was called and no other preset is measured;
- 43 sessions for 42 presets, the seeds of the configuration in each; `--snapshot` opens none for onsets;
- `generationTestCommand` gives `process.execPath`, `npm-cli.js`, `--prefix apps/krate-demo run test:host -- <generationTest>` and both variables as absolute paths;
- a snapshot without factory presets: exit 2; each defect of `requireReady` (T012's list): exit 2, and no seam that starts a command or a host was called;
- `onsets.json` has the form of plan 4.2 with one preset per line; the README has `Snapshot SHA-256: \`<hex>\``, the commit and the command;
- the script's text holds no folder name of `plugins/` other than `shared`.

**Implement** plan 3.9. It uses `openHostSession`, `adapterMaps`, `resolveConfiguration`, `readWav` and `analyseWav` of the application and `makeProject` of P16. It never calls another analysis. It ends only host processes that it started.

**Gate:** EVID. **Deferred to the main loop:** `node specs/krate-demo-phase18/evidence/lane-m18.mjs specs/krate-demo-phase18/evidence/acceptance-seraphis.json`.

### T028 [P] — Lane H18: the hand-written video

**Files:** new `EV/lane-h18.mjs`, `EV/lane-h18.test.mjs`. **Proves:** SC-014's H18 rows, FR-025, FR-025a, FR-037, SC-019's rules. **Text:** plan 3.9 "`lane-h18.mjs`", 7.4.

**Test first,** on planted project records for an invented plugin, no process started:
- exit 1, the last line naming the check, for each of: a segment with a third attempt (`attempts`); a missing artifact kind (`artifacts`); one wrong fact of the video (`video`); `ui_updates.seen` one too high (`r1.seen`); a segment with notes whose
  `audio` message lacks "audible where expected" (`audio`); a missing, an unfilled and a failed frame judgement (`judge`);
- `r1.seen` is presentation actions + page selections - `clearsWithoutVisibleChange`; with `coveredHighlight: null` nothing is subtracted;
- `prepare` prints the script's path and one file name per narration entry; `run` ends with exit 1 and "pending judgement" when all checks pass;
- `judge` with a passed judgement prints the video's path and SHA-256 and exits 0 without a question; `--keep <folder>` copies the project and compares; it refuses a folder that is not empty, inside the repository or inside `F:/tmp` by real path, and is
  named in no record;
- after a passing run no record holds the `--voices` folder in any of three spellings (back slashes, forward slashes, JSON escapes);
- each defect of `requireReady`, for `prepare` and for `run`: exit 2 and no seam called; also `run` with a locked desktop, with notifications on, without FFmpeg, and with a voice folder inside the repository or `F:/tmp`;
- `import-voice` starts in the voice folder with `--from .`; the script's text names no plugin.

**Implement** plan 3.9. The window, tool and video checks use the application's modules through `loadApp` (`src/capture/win32-query.ts`, `src/capture/ffmpeg-recorder.ts`, `src/assembly/check.ts`, `openProject(dir).status()`). Frames by `framePair` of
`P16/acceptance-frames.mjs`: two parameter changes and four of the covered passage. `--keep` follows `P16/lane-u16.mjs`, whose helpers are not exported.

**Gate:** EVID. **Deferred to the main loop:** `lane-h18.mjs prepare`, `run`, `judge`.

### T029 [P] — `collect-records.mjs`

**Files:** new `EV/collect-records.mjs`, `EV/collect-records.test.mjs`. **Proves:** SC-014, FR-036. **Text:** plan 3.9, 7.4. **Model:** `specs/krate-demo-phase17/evidence/lane-w17.mjs`.

**Test first,** in a small git repository in the test's folder: seven planted lane folders with changed, untracked and ignored (`listing-*.json`) files, one more folder that is not on the list, one untracked file beside them. After the run every file is
in this phase's records with its SHA-256, the seven are as committed, the other two are untouched, and `git status --porcelain` of the folder names only those two. A copy damaged by the seam `copyFile`: exit 1 and nothing restored. A missing
folder: exit 2 with its lane's name. A folder with only untracked files ends empty and is removed.

**Implement** plan 3.9: copy and compare all seven first, only then restore; each delete is one file by its own name from `git ls-files --others -z`. No wildcard, no recursive delete.

**Gate:** EVID. **Deferred to the main loop:** lane C18.

### T030 [P] — `pipeline-diff.mjs`

**Files:** new `EV/pipeline-diff.mjs`, `EV/pipeline-diff.test.mjs`. **Proves:** SC-014, FR-031. **Text:** plan 3.9 with its table of three ranges.

**Test first,** in a planted repository with an end-of-Phase-16 commit, a phase base and a working tree: `--check` fails and names the file for a changed file in no table, once each for a host `CMakeLists.txt`, a lock file, a demo lint, a shared helper file, an
acceptance script and an untracked file; for a listed file without a change; for an unknown class; for an unknown ID (`R1`, `R2`, an `E` or `G` row of `exceptions.md` are known); for a helper file that names a plugin. A file changed in both ranges
must be in tables 1 and 2. A complete file exits 0. Without `--check` it prints the missing rows and writes nothing.

**Implement** plan 3.9 over `isPipeline` and `isTestFile` of `EV/lane-common.mjs`; the end of Phase 16 is the constant `54852d58be76b0ac636d5e95cb80573a1ba58227`. Markers for the three tables:
`## Table 1`, `## Table 2`, `## Table 3`. T100 writes the file.

**Gate:** EVID.

### T031 [P] — `onboarding-cost.mjs`

**Files:** new `EV/onboarding-cost.mjs`, `EV/onboarding-cost.test.mjs`. **Proves:** SC-014, FR-032. **Text:** plan 3.9.

**Test first:** planted files are counted to the line (newline-terminated lines; added plus removed for changed ones; a new untracked file counts in full); the manual is not among the configuration files; the presentation code below
`plugins/<plugin>/src/` is on a line of its own; `--check` exits 1 when the table between the two markers differs and 0 when it is equal; no number is a bar.

**Implement** plan 3.9. **Gate:** EVID.

### T032 [P] — `unchanged-outputs.mjs` and its probe

**Files:** new `EV/unchanged-outputs.mjs`, `EV/unchanged-outputs.test.mjs`, `EV/unchanged-outputs.probe.ts`. **Proves:** SC-008, FR-017. **Text:** plan 3.9 with its six steps, 8.1, K12, K13.

**Test first:**
1. **The junction, before any other code** (plan 6): on a planted folder with one file, a junction to it is unlinked, gone, and the file is still there; a tree with a junction that is still there is not deleted.
2. Two small planted trees with a stand-in for the probe: equal outputs exit 0; one changed byte exits 1 and names the output; a changed rule text alone exits 0, and the number of replacements and the output they were in are printed.
3. Test edits in a planted repository: a removed line in an existing test file without a row exits 1 and names the file; a row with a wrong number and a row without a change exit 1; a new test file needs no row.
4. A tool that is missing (`tar.exe` in `%SystemRoot%\System32`): exit 2, nothing written.

**Implement** plan 3.9. The probe writes seven outputs for each of the three inputs (the Profundum file with each of its two snapshots; the fixture's reference file) with functions that exist at the phase base:
sidecar hash, authoring view, `catalog.json`, report as JSON and as text, compiled plan, `deterministicView` of the log from the tests' scripted host. In `now/`, `tsc --noEmit` and eslint run with the probe in place first. The two trees are the script's own
folder `F:/tmp/krate-demo-phase18/unchanged/`, made new and deleted by full name.

The agent may run the script once against the real tree if it stays below five minutes; the binding run is T053's.

**Gate:** EVID.

---

## G4 — Texts, sidecar review and the check of the phase [P]

### T040 [P] — The rule's texts in one step

**Files:** `src/validator/rules.ts` (:121-124); `authoring/FORMAT.md`, `authoring/AUTHORING.md`; `tests/fixtures/demo-files/rules/element_unavailable/reject.txt` (written by `npm run pin:reports`);
`tests/unit/{format-doc,authoring-doc}.test.ts`; `tests/helpers/demo-files.ts`; `EV/test-edits.md`. **Proves:** SC-009, FR-016. **Text:** plan 3.6 "Texts" and "The new illustration", PD5.

**Test first.**
- `format-doc.test.ts`: `MARKER` (:251), the malformed-marker test (:276) and the block reader know `<!-- context-illustration: <rule> -->`, and a misspelled form of it still throws. New case: there is exactly one such block, for `element_unavailable`; its file validated with
  `coveredPresentationContext()` has exactly the one error `element_unavailable`; validated with `presentationContext()` it has none; the `text` block equals the finding's lines in `renderReportText(report)`. The rule for the other illustrations
  (:560-575) stays as it is, and they are still at least five.
- The table case that compares `FORMAT.md` with `RULES` is red as soon as one side changes.
- `authoring-doc.test.ts`: "Reading the elements" names `coveredWhileExpanded` and says to collapse the panel first.

**Implement** every row of plan 3.6's table: trigger and fix hint in `rules.ts`, the same bytes in the rule table (`FORMAT.md:1424`), "The element must show" (:642-645), "Counting highlights" (:647-653), the new block in "Report illustrations", the
bullet in `AUTHORING.md` after :290-294, and `coveredPresentationContext()` beside `presentationContext()` (`tests/helpers/demo-files.ts:63`): `env.envelope_panel` covers `osc.wave_popup`. The texts name `example_synth` only.
Then `npm run pin:reports`; `git diff --stat` shows that only this rule's `reject.txt` changed. The copies of the documents in the closed trial folders keep their bytes.
Rows in `test-edits.md` for `format-doc.test.ts` and `reject.txt` with their numbers of removed lines.

**Checks of the task:** `npx vitest run tests/unit/format-doc.test.ts tests/unit/authoring-doc.test.ts tests/unit/authoring-examples-profundum.test.ts tests/unit/authoring-examples.test.ts` and the rule-fixture test. **Gate:** ORCH.

### T041 [P] — The review of the sidecar

**Files:** new `EV/records/sidecar-review.md`; `plugins/seraphis/demo/metadata.json` (corrections only). **Proves:** SC-002's rows, FR-005.

A second reader checks every statement against its source. Frozen form, which T042 parses: `| ID | Kind | Source | Verdict |`. Kind is `parameter`, `page`, `preset`, `feature` or `hint`; Source is one or more
`<path>:<line>` or `<path>:<line>-<line>` separated by `, `; Verdict is `pass` or `fail: <why>`.

1. Exactly one row for each of the 107 parameters, 7 pages, 42 presets, every feature and every hint.
2. The reader opens the cited lines and asks: does the source say this? A name, a guess from a title or a line about another control is a `fail`. Allowed files per kind are FR-005's; `tools/seraphis_preset_defs.h` only for presets.
3. A `fail` is corrected in the sidecar from the source, then the row is written again. No row stays open.
4. `npx vitest run tests/unit/metadata-seraphis-sidecar.test.ts` stays green after every correction.

The notes give the number of rows, of corrected statements, and three examples of what was wrong. **Gate:** ORCH, the plugin lints.

### T042 [P] — `check-phase18.mjs`

**Files:** new `EV/check-phase18.mjs`, `EV/check-phase18.test.mjs`. **Proves:** SC-014, SC-018, SC-020, SC-024 (rules), FR-024a, FR-033, FR-034a, FR-035. **Text:** plan 3.9 with the table of the thirteen checks and "`trialRecords`", 7.4.
**Model:** `P16/check-acceptance.mjs`.

**Test first:** a planted repository in which every check passes; then one defect each, the output naming the row or file:
- `acceptanceRows`: a missing row of S1 to S10 or O1 to O6; a link to no record; a record that did not pass;
- `exceptions`: an ID twice; no resolution; an `open` row; a slow preset that is not named, or without its milliseconds;
- `pipelineDiff`: its problems are passed on; `exitCriterion`: a changed file of FR-034a, and the same with a G entry that notes the user's agreement (printed as an exception to the criterion, not hidden);
- `sidecarReview`: a missing and a double ID, a cited line that does not exist, `tools/seraphis_preset_defs.h` for a parameter, a `fail` row;
- `onsets`: version 2; 41 rows; no default row; a stored `decision` or `slow` that `decide` does not give again; `stop: true`; a configuration, R2 state or preset description that disagrees; with `remedy` a missing line of 2026-12-26 under Phase 10's FR-074 or
  SC-026, or one in another commit than `soundExpected`; without it a changed Phase 10 file;
- `dataFile`: null trial members; no `manual.html` (correction 7);
- `startRecord`: the four defects of plan 7.4; `trialRecords`: the six cases of plan 7.4;
- `sameBuild`: two commits, two host hashes, a foreign voice hash; `textsInOneCommit`: a commit with `rules.ts` alone; `snapshotBeforeExamples`: examples in a commit without the snapshot;
- `voiceWording`: each of the two phrases that SC-024 forbids, in a Markdown file of `evidence/` and in the trial's `record.md`.

**Implement** plan 3.9. `decide` is imported from `lane-m18.mjs`, never written again. The line counts of `onboarding-cost.mjs` are printed and decide nothing. Exit 0 only when all thirteen give no problem. The script is specific to this phase (PD12).

**Gate:** EVID. **Deferred to the main loop:** lane C18.

---

## G5 — Integration of half A (sequential)

### T050 — `.gitattributes` and the CI step

**Files:** `.gitattributes`, `.github/workflows/demo-ci.yml`. **Proves:** FR-009, FR-022 (bytes), SC-025's step. Written, **not pushed**. **Text:** plan 8.3, 8.4.

1. After line 64, with a comment line: `specs/krate-demo-phase18/evidence/projects/** -text`. `git check-attr text -- specs/krate-demo-phase18/evidence/projects/seraphis/run-configuration.json` says `unset`.
2. In `native-windows`, after the step "metadata profundum" (:419-431), the step `metadata seraphis` of the same form, with `KRATE_DEMO_SERAPHIS_VST3: ${{ github.workspace }}/build/VST3/Release/Seraphis.vst3` and
   `npm run test:host -- tests/host-real/metadata-seraphis.test.ts`, one notice or one error. The job's 60 minutes, targets and path filters do not change (:276 builds the bundle).

**Verify:** `npx --yes yaml@2.6.1 valid < .github/workflows/demo-ci.yml`; `node tools/lint-gate-mirrors-ci.js`; `node tools/lint-serial-test-runs.js`; `node tools/lint-test-scope.js`; `node tools/lint-tidy-scope.js`. **Gate:** TOOLING.

### T051 — The list of test edits is right

**Files:** `EV/test-edits.md`. **Proves:** SC-008's second half.

`git diff -U0 <phase base> -- apps/krate-demo/tests`: for every existing file with a removed line there is one row with the exact number and a reason; there is no other row. Expected: `interfaces.test.ts`, `format-doc.test.ts` and `reject.txt`. Another
file in the diff is read line by line: when an assertion went, the task STOPS AND SURFACES with file and line; when a line only moved, it gets its row. New cases need none.

**Gate:** none.

### T052 — `lanes.md` and the PENDING-CI list

**Files:** new `EV/lanes.md`. **Proves:** the lane register. Form: `P16/lanes.md`, one table per lane with SC, Why a lane, What the user does first, Exact command, What it runs, Record, Pass, If it is red, Status.

Every lane of plan 10's table, in this order, with the full commands from the repository root (`<S>` and `<P>` written out):

| Lane | SC | Who | First | Record |
|---|---|---|---|---|
| W18 | 002, 012 | main loop | nothing; pandoc | `EV/projects/seraphis/manual.html` |
| B18 | 018, 021, 023 | main loop | half A committed; Seraphis, then Profundum | `P16/records/lane-b16-{seraphis,profundum}/` |
| M18 | 003, 017, 018 | main loop | B18 passed; nothing else running | `EV/records/lane-m18/`, `EV/records/onsets.json`, the snapshot with its README |
| H18 | 019 | main loop on the user's desktop | **the user** puts three voice files in a folder outside the repository and `F:/tmp`, unlocks the desktop, turns notifications off, leaves mouse and keyboard alone | `EV/records/lane-h18/` |
| T18 | 020 | **the user** | fills in the request, gives pack, manual and request to a fresh chat of an LLM of their choice, saves each reply, sends back only `message.txt`, confirms outline and narration | `specs/krate-demo/trials/<date>-seraphis-phase16-<n>/` |
| V18 | 021 | **the user** | one voice file for each narration entry; keeps the folder | `P16/records/lane-v16-seraphis/` |
| A18 | 021 | main loop on the user's desktop | as H18 | `P16/records/lane-a16-seraphis/` |
| P18 | 023 | the same desktop session, no commit in between | as H18, with the Profundum voice files of Phase 16 | `P16/records/lane-a16-profundum/` |
| U18 | 022 | **the user** | watches the whole video with sound, answers six questions, may name a folder | `P16/records/lane-u16-seraphis/` |
| C18 | 002, 008, 015, 018, 020, 023, 024 | main loop | U18 and P18 passed; records of the phase committed as the script asks | the four result files |
| CI | 025 | **the user** | opens the one roadmap pull request | log lines in `compliance.md` |

The file also holds:
- **Shared rules:** one lane at a time, alone; exit codes; no commit of `P16/records/` between B18 and C18; `F:/tmp/krate-demo-phase16/` stays and `node tools/clean-test-output.js --apply` does not run until U18 **and** P18 have passed; the main loop checks
  that before it starts the verify stage.
- **The stop after half A:** the numbered steps of T060, copied.
- **C18 in order:** `node --test "specs/krate-demo-phase18/evidence/*.test.mjs"` with 0 failed and 0 skipped; `collect-records.mjs`; `pipeline-diff.mjs --check`; `onboarding-cost.mjs --check`; `unchanged-outputs.mjs`;
  `node tools/lint-demo-no-ai.js --root specs/krate-demo-phase18/evidence`; `check-phase18.mjs`.
- **T18:** the proposed "Depth" text of plan 10; one feedback after the bar round when the file never opens the drawer; the two exact lines for "## Lessons" of `record.md` and where they go after a second `finish`; the command that writes a `record.md` for an attempt that
  missed the bar, as one line: `node --input-type=module -e "import fs from 'node:fs'; import { recordMarkdown } from './specs/krate-demo-phase16/evidence/trial-record.mjs'; fs.writeFileSync(process.argv[1] + '/record.md', recordMarkdown(process.argv[1]))" <trial folder>`.
  The task checks in `trial-record.mjs` what the function returns and corrects the line if it differs. A corrected text or datum gets its G or E entry first (FR-027).
- **After T18:** the main loop fills the four trial members of `<S>`.
- **U18, question 6** is read as "the demonstration of the second plugin".
- **After a red lane** and **Restarts:** the rules of plan 10 and the four steps of the spec under "Restarts", copied.
- **Not needed,** with the reason: pluginval, `tools/gen-screenshots.js`, clang-tidy, ASan, the CPU lane, a new Profundum trial.
- **PENDING-CI** (SC-025): `demo-ci.yml`, job `orchestrator-windows`: "vitest", "contract tests", "no-ai check", "plugin-names check"; job `native-windows`: "metadata profundum" and the new "metadata seraphis", within 60 minutes.

The words of rule 11 apply: the register says "the voice files" and nothing about whose they are.

**Gate:** none.

### T053 — The checks of half A

**Files:** new `EV/records/half-a.md`. No source change; a red is fixed by the gate's fixer in the file that owns it.

Run and quote the last line of each:
1. `node --test "specs/krate-demo-phase18/evidence/*.test.mjs"` (the anchor case is skipped, "W18 has not run"; nothing else is) and
   `node --test "specs/krate-demo-phase16/evidence/*.test.mjs"`.
2. `node specs/krate-demo-phase18/evidence/unchanged-outputs.mjs` for real: exit 0, with the number of replaced texts. Started detached when it could pass 270 s; waits of at most 270 s.
3. From `apps/krate-demo`: `npm run typecheck`, `npm run lint`, `npm test`, `npm run test:contracts`.
4. Lints: `lint-serial-test-runs.js`, `lint-test-scope.js`, `lint-tidy-scope.js`, `lint-plugin-state-paths.js`, `lint-plugin-editor-baseline.js`, `lint-audio-thread-allocations.js`, `lint-demo-plugin-names.js` and `lint-demo-no-ai.js` (each of the last two also with
   `--self-test`), and `node tools/lint-demo-no-ai.js --root specs/krate-demo-phase18/evidence`.
5. `git diff --exit-code <phase base> -- apps/krate-demo/package.json apps/krate-demo/package-lock.json`, and the same for FR-034a's list.
6. `git status --porcelain`: every path is inside rule 1's fence.

**Gate:** ORCH, TOOLING.

---

## G6 — Stop for the lanes of half A (sequential)

### T060 — Look for the results of W18, B18 and M18

**Files:** none. **Proves:** FR-035's order.

Look, with read-only commands, and report each point as present or missing:
1. `EV/projects/seraphis/manual.html` exists.
2. `P16/records/lane-b16-seraphis/result.json` and `…-profundum/result.json`: `buildProblems` gives none for both, and both name one commit.
3. `EV/records/lane-m18/result.json` has `pass: true`; `EV/records/onsets.json` has version 1, 42 rows and the default row; `decide` gives the stored decision; `stop` is false.
4. `tests/fixtures/demo-files/seraphis/{plugin-metadata.json,README.md}` exist, are tracked by git and unchanged; the SHA-256 is the README's; the snapshot's sidecar hash is that of the present sidecar.
5. Each preset of `decision.slow` has plan 3.8's sentence at the end of its description with its number, is named under E2 in `exceptions.md`, and its review row also cites its line of `onsets.json`. No other preset has the sentence.
6. The sidecar and half A's code are committed.

**All present:** done, and the notes say `remedy: true` or `false`. **Something missing:** `blocked` with the list and the main loop's steps:

1. Commit half A (the texts of T040 in one commit). Run W18.
2. B18 for `<S>`, then `<P>`. Run `node specs/krate-demo-phase18/evidence/lane-m18.mjs specs/krate-demo-phase18/evidence/acceptance-seraphis.json`.
3. `decision.stop`: ask the user; nothing is lowered (FR-024). Otherwise append the sentence that the lane prints to each named preset, name them with their milliseconds under E2, and add the line of `onsets.json` to their review rows.
4. `npx vitest run tests/unit/metadata-seraphis-sidecar.test.ts` from `apps/krate-demo`. Commit. When the sidecar changed: B18 for both again, then `lane-m18.mjs <S> --snapshot`. The onsets are not measured again.
5. Commit the snapshot, its README, the manual page and `EV/records/`. **`P16/records/` stays uncommitted** until C18 has copied and restored it.
6. `node --test specs/krate-demo-phase18/evidence/phase18-data.test.mjs`: with a remedy only the window case may be red.
7. Add a dated line below, resume as "Dispatch instructions" says.

**Gate:** none.

**2026-12-27:** W18, B18 (Seraphis and Profundum, commit `089fc1c0c`) and M18 have passed. `remedy: true`, `stop: false`, `slow: []`: 1 of 42 presets passes the check of today, all 42 and the default sound pass per segment, the latest onset is 2450 ms (`preset.cinematic.approach_vector`). No description changes, so B18 and M18 are not repeated. The first run of M18 failed before any sound: the lane gave the host another TEMP than the one that held the session's profile. Fixed in `lane-m18.mjs`, with a test.

---

# Half B

Rule 14 binds every task of G7 to G9.

## G7 — Refinement R2, only if measured (sequential)

**Both tasks:** with `decision.remedy: false` they change nothing and return done with the note "not needed: `onsets.json` `decision.remedy` is false". Then T070 alone still sets E2 to `resolved` (`data`, FR-024a).

### T070 — The entry and Phase 10's two lines

**Files:** `EV/exceptions.md`, `specs/krate-demo-phase10/spec.md`. **Proves:** FR-024's last bullet, FR-030.

E2 gets the resolution `contract: R2`, the measured numbers and the files; a row `R2` says why every plugin gets it. Then one line each, dated 2026-12-26, directly under FR-074 (:715-722) and under SC-026 of Phase 10's spec: it names the user's ruling (this
spec, Clarifications Q1) and says that 0 now asks for one audible 50 ms window in each segment with a note. The line under FR-074 also has the sentence of plan 3.7 about takes recorded with 0 before. No other word of that file changes. The notes tell the main loop
that these lines, T071's code and the configuration go into **one commit** (`onsets` checks it).

**Gate:** none.

### T071 — One audible window per segment

**Files:** `src/engine/{segment,pieces}.ts`, `src/capture/{types,verify,controller}.ts`, `contracts/execution/run-configuration.schema.json` (`$comment`), `EV/projects/seraphis/run-configuration.json`;
`tests/unit/{capture-audio,capture-takes,engine-pieces,engine-segment}.test.ts`. **Proves:** SC-012a, FR-024. **Text:** plan 3.7, PD8, PD11.

**Test first,** the row SC-012a of plan 7.1; WAVs from `tests/helpers/capture-wav.ts`:
- `capture-audio.test.ts` with `soundExpected: true` and no intervals: zeros give `audio_invalid`; exactly one 50 ms window above -60 dBFS late in the content passes with a message that ends in "audible where expected"; one of two notes silent passes. With intervals of 250 ms, a note
  that is silent there still gives `audio_invalid`. The case at :130 stays;
- `capture-takes.test.ts` **through the real controller's `finish`** (`rig`, `contentOf`, `finishTake`): `audibleIntervals: []` with `soundExpected: true` and a silent WAV gives `audio_invalid`; with one loud window the take completes and the message has its
  ending; a silent WAV without `soundExpected` completes as today;
- `engine-pieces.test.ts`: the intervals of every existing case are equal to today's;
- `engine-segment.test.ts`: the take's content has `soundExpected: true` for a note with window 0, and no such member for a note with 250 and for no note with 0; `Object.keys` of the schema's properties equal today's list;
- `phase18-data.test.mjs`, the window case, is already red.

**Implement** plan 3.7: `soundExpected?: true` in `TakeContent` and `TakeFacts`; set in `#finishTake` (:1118-1120) through `audibleIntervals(…, 1).length > 0`; passed on in `#facts` (:842-862); one condition in `verifyAudio` (:481). The comments that say "0 means no check" and the
schema's `$comment` with the sentence about old takes. `"audibleWindowMs": 0` in Seraphis's configuration. No test line is removed, no schema member added.

**Gate:** ORCH; EVID for `phase18-data.test.mjs`.

---

## G8 — The Seraphis tests [P]

### T080 [P] — The examples test (red)

**Files:** new `tests/unit/authoring-examples-seraphis.test.ts`. **Proves:** SC-010, FR-019, FR-020. **Model:** `tests/unit/authoring-examples-profundum.test.ts`.

Cases:
- the folder has exactly the 23 names: Profundum's 21, `action-presentation-expand.json`, `action-presentation-collapse.json`; they are the supported kinds of the committed snapshot plus the two walkthroughs; no file for `scroll_to`;
- each validates with 0 errors, 0 warnings and 0 review items; no file contains a CR byte;
- `walkthrough.json` has at least two segments and no presentation action;
- `walkthrough-presentation.json`: at least two segments, `targetDurationMs` and timeline from 30 to 90 s, MIDI, one narration entry per segment, an expanded drawer page (`entry.panels` with `drawer`, or `expand`), and at least two parameter changes on visible controls, counted by
  `visibleChanges` of `P16/trial-rules.mjs`;
- **the passage** (`coveredHighlight` of `lane-data.json`): in the first segment, in this order, `highlight` of a macro, `expand` of `drawer`, `clear_all_highlights`. `compile` shows that the segment has no MIDI item at all (PD7); no other highlight is set in it; of its
  presentation actions and page selections all but one change something that shows, so the expected number is 4.

A missing folder gives an empty list, so that each case fails by an assertion (:86 of the model). **Expected red until G9.** The task proves its own logic with three planted documents in memory: a second highlight in the passage, a note in the first segment, a passage in the second
segment; each is refused by the test's own functions.

**Gate:** ORCH, documented red.

### T081 [P] — The pack test (red)

**Files:** new `tests/unit/authoring-pack-seraphis.test.ts`. **Proves:** SC-011, FR-021, FR-015. **Model:** `tests/unit/authoring-pack-profundum.test.ts`.

Both packs are built in a temporary folder by `buildPack` and `writePack`, as `export-pack` does: `FORMAT.md`, `demo-file.schema.json` and `AUTHORING.md` are equal byte for byte; the two file lists differ only below `examples/`; the catalog has 107 parameters, 245 elements, 42 presets and 7 pages,
validates and has no difference from the tables; exactly the six elements of FR-012 carry `coveredWhileExpanded: ["drawer"]`; the pack has the 23 examples; no file holds a drive path, the user name or the machine name, both read from `os` at run time.
**Expected red until G9**, by an assertion: the pack is built inside a function that turns the exporter's refusal into a failed `expect`.

**Gate:** ORCH, documented red.

### T082 [P] — Seraphis's six covered elements

**Files:** new `tests/unit/validator-seraphis.test.ts`. **Proves:** SC-006, FR-012, FR-013.

For every element outside `drawer` that allows `highlight`, a generated file expands the drawer and highlights the element; it is validated with the committed snapshot. The refused set equals the six identifiers, **written out by hand** in the test, each `element_unavailable` with `allowed.values`
`["drawer"]`. The same with the drawer collapsed: the refused set is empty. The same with `entry.panels`. The number of tried elements is asserted to be greater than 6 and equal to the count in the snapshot. A comment names the plugin's own pin,
`Seraphis_PresentationNotShown` (`plugins/seraphis/tests/unit/presentation/presentation_highlight_test.cpp:720`). Red shown with the relation taken out of the snapshot in memory: the refused set is then empty.

**Gate:** ORCH.

### T083 [P] — The committed snapshot

**Files:** `tests/unit/reference-files.test.ts` (one new `describe`, no line removed). **Proves:** SC-003, FR-008.

The snapshot's SHA-256 equals the README's; `readSnapshot` reads it as version 1; `presentationProblems` gives `[]`; 245 elements, 107 parameters, 42 presets; the authoring view's pages, features, preset descriptions, use cases, hints, pronunciation and `coveredElements` equal the sidecar's, sorted as the
generator sorts them; the snapshot's sidecar hash equals `readSidecar`'s. Red shown with one changed description in memory.

**Gate:** ORCH.

---

## G9 — The Seraphis examples [P]

All three: files in `authoring/examples/seraphis/`, LF, UTF-8, the form of `authoring/examples/profundum/`; identifiers only from the committed snapshot; every sentence of a narration from the manual, with a reference; no preset that the check in use fails
(`passesPerSegment` with a remedy, else `passesToday`, from `onsets.json`). Notes end early enough for the release (DS8). **Failing tests:** T080 and T081. Each task runs `npx vitest run tests/unit/authoring-examples-seraphis.test.ts -t "<its file names>"` and quotes its own names green; the
two whole files are green at the gate after the group.

### T090 [P] — Ten action examples

**Files:** new `authoring/examples/seraphis/action-{capture_marker,load_preset,midi-play_chord,midi-play_events,midi-play_note,midi-play_pattern,select_page,set_parameter,sweep_parameter,wait}.json`. **Proves:** FR-019, SC-010 (their rows).

One file per action kind, about that kind, as Profundum's file of the same name is. `action-select_page.json` opens the drawer first, because a page shows only then. `play_pattern` uses one of the three shared patterns. `set_parameter` and `sweep_parameter` use automatable parameters of the
snapshot. Each 0 / 0 / 0.

**Gate:** ORCH.

### T091 [P] — Eleven presentation examples

**Files:** new `authoring/examples/seraphis/action-presentation-{clear_all_highlights,clear_highlight,close,collapse,expand,hide_tooltip,highlight,open,reset_presentation_state,select,show_tooltip}.json`.
**Proves:** FR-019, SC-010 (their rows).

As T090. `expand` and `collapse` use `drawer` and show why: a page control is highlighted while it is open, a macro after it is closed. No file highlights one of the six covered elements with the drawer open. Elements and their actions are read from the snapshot.

**Gate:** ORCH.

### T092 [P] — The two walkthroughs

**Files:** new `authoring/examples/seraphis/{walkthrough,walkthrough-presentation}.json`. **Proves:** FR-020, SC-010. **Text:** plan 3.8 "The hand-written demonstration" with its table of three segments.

`walkthrough-presentation.json`: 45 to 60 s, the segments `overview`, `macros` and `drawer_page`, three narration entries.
- `overview` has no MIDI at all: highlight `macros.macro_dissolve`; wait; `expand` `drawer`; wait; `clear_all_highlights`; wait; `select_page` `page.atmos`; wait; `collapse` `drawer`; wait. Its waits are long enough for the validator's rules on visible changes.
- `macros`: an entry preset that passes the check in use, with a `firstAudibleMs` below the chord's length; drawer collapsed; a chord; `macro.bloom` ramped over 2 s in view; the notes end early.
- `drawer_page`: `entry.panels` opens `drawer`, `entry.pageId` is `page.life_env`; `env.stage_one` or a second control of that page ramped in view; one held note.
- Few voices, so that the plugin keeps real time (K6).

`walkthrough.json`: at least two segments, no presentation action. The segment ID `overview` and the one clear without a visible change are what `lane-data.json` says; that file does not change.
Also run `node --test specs/krate-demo-phase18/evidence/phase18-data.test.mjs`. **Deferred to the main loop:** the video itself, lane H18.

**Gate:** ORCH.

---

## G10 — Closing integration (sequential, last group)

### T100 — The first rows of the results

**Files:** new `EV/{pipeline-diff,onboarding,acceptance}.md`; `EV/exceptions.md`. **Proves:** FR-030 to FR-033 as far as the code goes.

- `pipeline-diff.md`: three tables as T030 fixed them. `node specs/krate-demo-phase18/evidence/pipeline-diff.mjs` prints the missing rows; the task writes Class, ID and Why for each by reading the diff. Table 1 has only `contract` with `R1` or `R2`, unless `exceptions.md` has the E or G entry. Table 2 has
  Phase 17's files of FR-031. `--check` exits 0.
- `onboarding.md`: the script's table between its markers, one sentence that these numbers are a report and no bar; `--check` exits 0.
- `acceptance.md`: `| ID | Claim | Evidence |` with S1 to S10 (plan §19.5) and O1 to O6 (roadmap :1779-1787). Each row links the record its lane will write; a row whose record does not exist says `open: lane <id>`. No row claims a pass.
- `exceptions.md`: E1, E3 to E8 `resolved` with their evidence as far as it exists now; E2 as T070 left it. Exceptions that G3 to G9 found are there already (rule 5); the task compares the notes of all tasks with the list.

**Gate:** EVID.

### T101 — Closing checks, PENDING-CI and deferred lanes

**Files:** new `EV/records/closing.md`. No source change; a red is fixed by the closing gate's fixer in the file that owns it.

Run and quote the last line of each:
1. T053's points 1 to 6 again, on the tree of half B. Point 1 has **0 skipped** cases now. `test-edits.md` is still exact (T071 and T083 remove no line).
2. `node specs/krate-demo-phase18/evidence/pipeline-diff.mjs --check` and `onboarding-cost.mjs --check`.
3. `node specs/krate-demo-phase18/evidence/check-phase18.mjs`: exit 1 is expected here. The problems must be only of checks that wait for lanes or commits (`acceptanceRows`, `dataFile`, `trialRecords`, `sameBuild`, `snapshotBeforeExamples`, `textsInOneCommit`, and `onsets` only
   for R2's commit). `exceptions`, `pipelineDiff`, `exitCriterion`, `sidecarReview`, `startRecord` and `voiceWording` give no problem.
4. `git diff --stat <phase base> -- plugins dsp` names only `plugins/seraphis/demo/metadata.json`; the file list of `git diff --name-only <phase base>` lies in rule 1's fence.
5. **PENDING-CI:** SC-025, with the two jobs and six steps, copied from `lanes.md`.
6. **Deferred lanes, not run by any agent,** each with its command from `lanes.md`: H18, T18, V18, A18, P18, U18, C18, CI; W18, B18 and M18 with their records.
7. What the main loop commits together: `rules.ts`, `FORMAT.md` and `AUTHORING.md`; R2's code, Phase 10's lines and the configuration; the examples only after the snapshot. `P16/records/` stays out.
8. The agents' scratch folders below `F:/tmp/krate-demo-phase18/` are gone, each deleted by the task that made it. `F:/tmp/krate-demo-phase16/` and `build/krate-demo-probes` are still there.

**Gate:** the closing gate, all lanes, with `lint-odr.js` and clang-tidy reporting that no C++ changed. Expected reds: none.

---

## Notes for the comply step

- Until the lanes have run: SC-017 and SC-018 are read from M18's records; SC-019 to SC-024 are `pending-lane`; SC-025 is `pending-ci`. SC-012 is met in its "all four null" form until T18, and SC-002's anchor check against `manual.html` needs W18.
- No row passes on a script's unit tests alone: SC-014 proves the rules, the lane's record proves the claim.
- SC-012a and FR-024: with `decision.remedy: false` the row says "not built, by FR-024", with the numbers of `onsets.json`.
- The stage must not run the workflow's cleanup while U18 or P18 is open (plan 0.1, 8.5).
- Follow-ups outside this phase: the editor bugs of Phase 13 FR-060; the length of `native-windows` (K8).
