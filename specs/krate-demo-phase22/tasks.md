# Tasks: Krate Demo Phase 22, Demo Formats and Publishing Presets

**Spec:** `specs/krate-demo-phase22/spec.md` (DS1 to DS14, FR-001 to FR-073, SC-001 to SC-036).
**Plan:** `specs/krate-demo-phase22/plan.md` (0 corrections C1 to C11 and texts R1 to R9, 2.1 order of a preset export, 3 modules, 4 contracts, 6 safety, 7 tests,
8 integration, 10 lanes, 12 PD1 to PD27).
**Roadmap:** `specs/Krate-demo-roadmap.md`, Phase 22.
**Date:** 2026-12-27. **Branch:** `feat/krate-demo`. HEAD at writing: `4292afd3e`.
**Status:** DRAFT task list. Nothing is implemented, built or run. **Platform:** Windows only.

**THE APPLICATION CONTAINS NO AI:** no model call, no speech service, no MCP server, no network call. A task that would add one is defective.

---

## How to read this file

- Groups run in order. A group marked **[P]** runs its tasks at the same time. Each of its tasks creates new files, or edits an existing file that is no barrel, index,
  configuration, schema, shared test or workflow file and that no other task of the group touches. File lists are pairwise disjoint within a [P] group. This is the reading of [P]
  that Phases 12 and 14 to 18 used.
- **Every edit of a shared file is in a sequential group:** `.gitattributes` and `spec.md` in G1; the contract schemas with their fixtures and tests, `rules.ts`, the barrel files
  (`src/*/index.ts`), `usage.ts`, `run.ts`, `kinds.ts`, the pinned-list tests and the common test helpers in G3. G3 writes all shared lines up front, with a compiling
  placeholder where a shared file imports a module that a later task writes. So G4 to G7 are parallel.
- Each task is the executor's binding instruction. Where it names a section of `plan.md`, a PD or an SC row, **that text binds the task as if copied here**, as amended by
  "Corrections to the plan". Every clause of an SC row that a task proves is an assertion.
- **Canonical order: failing test → implement → zero warnings → tests pass.** This phase has no probe task, so there is no exemption.
- Paths without a prefix are below `apps/krate-demo/`. `EV/` = `specs/krate-demo-phase22/evidence/`. `P16/`, `P8/`, `P11/` = the `evidence/` folder of that phase.
- **Find code by its name, not by a line number.** The plan's line numbers are of `7ffd2ef21`.

### Preconditions the main loop meets before the build stage

1. `spec.md`, `plan.md` and this file are committed. `git status --porcelain -- apps/krate-demo` is empty.
2. `apps/krate-demo/node_modules` exists. FFmpeg 9.1 or newer is installed (only G8 needs it).
3. No two phase workflows run in this working tree at the same time, and Phase 25 is not being built (it edits the files of G3 too).
4. `node tools/clean-test-output.js --apply` does not run, and no Krate Demo phase is closed through the workflow, before lane E22 has passed (plan C10 and section 10). It deletes
   `F:/tmp/krate-demo-phase16/`, which E22 needs, and `build/krate-demo-probes`.

### Dispatch instructions (read before converting this file into groups)

- **`native_targets`:** `[]`. **`test_targets`:** `[]`. **`plugins_touched`:** `[]`. No `gate_prefix`, no `build_tree`. No C++, CMake, plugin, `package.json` or CI file changes.
- **`parallel=true`:** G2, G4, G5, G6, G7. **Sequential:** G1, G3, G8, G9.
- **Gate per group:** G1: none. G2 to G8: ORCH. G9: the closing gate (ORCH; the native and tooling lanes have no file of this phase).
- **No gate lane reaches files under `specs/`.** A task that writes or changes an evidence script runs lane EVID on it and quotes the last lines. T102 runs all of them together.
- **Planned stops:** none. A task stops (`blocked`) when it needs a frozen signature changed, an assertion dropped, a path outside rule 1, C++ or a plugin change, or a ruling that
  neither spec nor plan holds.

### Rules every task obeys (a task that breaks one is defective)

1. **Scope fence.** Only the paths of the tasks' **Files** lines change. **Never:** `plugins/`, `dsp/`, `host/`, `fixture-plugin/`, `patterns/`, `tools/`, `.github/`, `.claude/`, any
   `CLAUDE.md`, `package.json`, `package-lock.json`, the tsconfig, lint and vitest configurations, `contracts/assembly/render-configuration.schema.json`, the host-protocol, capture,
   execution, narration and presentation contracts, `authoring/examples/seraphis/`, and any file of another phase's folder.
2. **Never the user's real setup.** Tests use the example synth's files, committed snapshots and generated media in a temporary folder (`useTempDir`). No gate test starts a host, a
   plugin, FFmpeg, a window or the network, or reads a system VST3 folder, `ProgramData` or the user's settings. The cases with a real FFmpeg lie in `tests/assembly-real/`: opt-in,
   off by default, run only by `npm run test:assembly`.
3. **Never a lane of the main loop or the user** ("Lanes" below). The task writes the script, tests its rules on planted records, and returns done with the note "deferred to the main
   loop at close: run `<script>`". The same for any measurement longer than about five minutes.
4. **Test edits.** No assertion is dropped, loosened or skipped. A task that removes or changes a line of a test file which exists at the phase base puts the row
   `file | removed lines | reason` into its notes. T100 collects them in `EV/test-edits.md`. (No parallel task writes that file.)
5. **No total is pinned.** No new or changed test fixes the number of rules, types' files or catalog members that Phase 25 changes too. It compares with the code's table (FR-073).
6. **No real name in code.** No name of a real plugin, or of its parameters or presets, in `src/`, `contracts/`, `publishing/`, `FORMAT.md`, `AUTHORING.md` or `GUIDE.md`. Texts use `example_synth`.
7. **Meaning, not position.** No coordinate in a demo file, the catalog, the snapshot, the change report or a preset. Nothing generates input.
8. **Evidence scripts:** ES modules for Node 24, built-ins only (the application's modules through `loadApp`), nothing runs on import (`import.meta.main`), no stdin, no socket. Each
   exports its pure functions and `main(argv, seams)`. Exit 0 = passed; 1 = a check failed or a judgement is open; 2 = usage or a missing precondition with nothing started. The last
   line is `<lane>: PASS <n>/<n> checks` or names the check. Tests: `fs.mkdtempSync`, that folder deleted by its full name, no wildcard.
9. **What a [P] task may run,** from `apps/krate-demo`: `npx tsc --noEmit -p tsconfig.json` (it judges only errors in its own files), `npx eslint --max-warnings 0 <own files>`,
   `npx vitest run <own tests>`, `node --test <own contract test>`; and EVID on its own scripts. The full suite is the gate's work. Another task's half-written file is no finding.
10. **Red first.** Each new case is run before the implementation and its red is quoted in the notes. Where the code is there already, the task shows the red with a planted wrong
    input and says so.
11. **Private data.** No file holds a user name, a machine name or the path of a voice folder. Voice files are AI-generated: a file says "the voice files" and names no person.
12. **Scratch** is a new folder of the task's own below `F:/tmp/krate-demo-phase22/`, deleted by its full name. Never a wildcard, never a file of someone else.
    `F:/tmp/krate-demo-phase16/` is never touched. `node tools/clean-test-output.js --apply` never runs.
13. **Zero warnings** in tsc, eslint and vitest. No commit, no push, no CI trigger: the main loop does those.
14. A **placeholder** throws `new Error('not implemented yet (Tnnn)')`, has its final signature and passes tsc and eslint. No placeholder is left after G6.

### Lanes (referenced by every task)

- **ORCH**, from `apps/krate-demo`: `npm run typecheck`, `npm run lint`, `npm test`, `npm run test:contracts`, `npm run check:no-ai`, `npm run check:plugin-names`.
- **EVID**, run by the task itself from the repository root: `node --check <script>`, `node --test <its .test.mjs>`; all: `node --test "specs/krate-demo-phase22/evidence/*.test.mjs"`.
- **FFMPEG**, opt-in, agent-run, alone on the machine: `npm run test:assembly` (T090 only).
- **NATIVE, TOOLING:** nothing in this phase.
- **Main loop or user only:** B22, T22, E22, L22, CI. T101 registers them.

### Corrections to the plan made in this list (binding; every assertion of plan section 7 is kept)

1. **Plan step 3 (one commit) spans G3 and G4** (T020, T021, T030 to T032). The main loop commits them together (FR-071, PD27). Between the two gates the reds of the table below are expected.
2. **`GUIDE.md` comes in G4, not in step 12.** It needs only the usage lines (T024), the five presets (T022) and `EV/trial-rules.mjs`, which the same task writes.
3. **SC-001 is split by owner,** so that no test waits for a parallel task: `demo-types.test.ts` compares enum and `FORMAT.md` (T020);
   `authoring-type-templates.test.ts` compares `AUTHORING.md` (T032); `guide-doc.test.ts` compares `GUIDE.md` (T033). Each has its planted difference.
4. **More tests pin what this phase changes than plan 7.4 lists.** They belong to the task named: `validator-tables.test.ts` and `format-doc.test.ts` pin 58 rules (T020);
   `assembly-scaffold.test.ts` pins `TEXT_ROLES` (T036) and the compositor's operations (T023), `interfaces.test.ts` its keys (T023); `metadata-command`, `metadata-presentation`
   and `metadata-references.test.ts` hold change-list texts (T034); `export-pack-usage`, `run-cli`, `export-pack-cli` and `assembly-inputs.test.ts` hold usage or help texts (T024).
5. **The hold arithmetic's old copy, the type demos and the fake's new calls are written in G3** (T026), before `holds.ts` changes, so the parallel tasks share them.
6. **`publishing/*.json` and the publishing schema come in G3** (T022), because the guide and `publishing.ts` are compared with them at the same time.
7. **`contentFramesOf`** is the name of the "one exported function" of plan 3.8 in `src/assembly/timeline.ts` (T036; used by T054).
8. **The verdict column of SC-012's table** is asserted in `catalog-diff-cli.test.ts` (T051), its uses and pointers in `changed-uses.test.ts` (T035), because the verdict needs the validator.

9. **Phase 25 is built (main loop, 2026-12-27).** Its rows, documents and examples stand as they are. For this phase that means:
   - **T031:** `firstRunningBefore` keeps every check that `quietBefore` has at the phase base: notes with `soundsUntilMs` (a pedal makes it later), transitions,
     `controllers`, and `settles(...)`, which also counts a `program_change`. Test 1 gets the cases of the amended SC-010: a note held by a pedal, a moving
     controller, a settling `program_change`. The first in file order wins when several still run.
   - **T023** also puts `export` before `controlOf` and its two types in `src/validator/timeline.ts`, and nothing else there, so that T035 can use it while
     T031 edits that file.
   - **T021:** the enum of `entity` holds `covered`, `midi` and `value`. A `midi` line has a `member` and no `id`.
   - **T034:** `midiLines` and the `midi` branch of `formatLine` stay as they are.
   - **T035:** `changedUses` finds the uses of a `midi` line as the amended FR-024 says. It reads the two lists from the line's `from` and `to`, which are canonical
     JSON, and finds an action's entry with the validator's own mapping of an action to a controller (`controlOf` in `src/validator/timeline.ts`). `isProse` is false for `midi`.
   - **T032:** `### Reading changes.json` says what a `midi` line means: compare the entry of the controller you use.
   - **T020:** the number of rules at the phase base is Phase 25's, not 58. Correction 4 stands: the tests compare with `RULES`.
   - **The plan's line numbers** are older than Phase 25. Find code by its name.
10. **Timeouts under load** (as Phase 25, correction 12): a case whose only failure is a timeout is run again alone, its whole file, once. When it passes, it is reported as load
    and counted green. No limit is raised, and the user's own processes are never stopped.

11. **Four test files the plan missed (main loop, 2026-12-27; the stop of T024 and T025).** They hold a full table over the commands or the artifact kinds, so they
    follow T024 and T025. The main loop edited them: `tests/helpers/workflow-chain.ts` (`catalog-diff` belongs to no step), `tests/helpers/fixture-project.ts` and
    `tests/unit/record.test.ts` (the paths of the four published kinds; a recorded one is the 17th entry beside the fixture's 16), `tests/unit/assembly-cli.test.ts` (the
    usage line of `export` with ` [--preset <id>]`). No assertion is loosened. T100 lists them in `EV/test-edits.md`. T024 and T025 are done.
    **The same rule for later tasks:** a test file or test helper outside a task's list that must follow only because a table over all commands, kinds, rules, entities or
    schemas got a new row, or because it pins a text this phase changes on purpose, may be edited by the task or by the gate's fixer. The assertion stays as strict as it was, and the
    edit gets its row for `EV/test-edits.md`. Two parallel tasks that need the same file leave it to the gate's fixer.
12. **T031 also writes the three pinned texts** `tests/fixtures/demo-files/rules/<rule>/reject.txt` with `npm run pin:reports` (`report-text.test.ts`), and only those three may change.
13. **Three evidence scripts of Phases 16 and 18 follow the four published kinds (main loop, 2026-12-27; after the build).**
    `planted-project.test.mjs` and `acceptance-checks.mjs` of Phase 16 and `lane-h18.mjs` of Phase 18 walked over every artifact kind, so they
    asked for the files of a preset export in a project that has none. Four test files were red. The scripts now leave out the kinds that are keyed by a
    publishing preset; the twelve other kinds are asked for as before, and `lane-h18.mjs` still judges the state of a published file that exists. Phase 26
    uses these scripts again. The tests' assertions are unchanged, and the twelve is now stated. All 41 test files of Phases 16, 17, 18, 22 and 25 pass.

### Expected reds, by gate

| After | Red and expected | Anything else red |
|---|---|---|
| G1, G2 | none | a defect |
| G3 | `validator-rules.test.ts`: the cases that need the fixture folders of `narration_wait_not_quiet`, `narration_wait_too_short`, `narration_wait_missing` (T031). `authoring-doc.test.ts`: the cases that find a `demoType` value without a template (T032). By an assertion, never as a load error. `report-text.test.ts`: four cases ("SC-006 pinned renderings", "SC-006 every rule pin shows its rule...", "SC-011 every report validates against the report schema", "FR-045 determinism"), because they walk the same missing fixture folders (T031); two of them fail with ENOENT, and that is accepted | a defect |
| G4 | none | a defect |
| G5 | `authoring-examples-types.test.ts`, `authoring-examples-profundum.test.ts`, `authoring-pack-profundum.test.ts`: the seven `type-*.json` are missing (T072 to T075). By an assertion | a defect |
| G6 to G9 | none | a defect |

### Dependency overview

```
G1      T001 spec texts, phase base, .gitattributes
G2 [P]  T010 base findings · T011 default export                                      (written by unchanged code)
G3      T020 demo-file format → T021 catalog contracts → T022 assembly contracts, presets → T023 entry types
        → T024 command line → T025 kinds → T026 test helpers
G4 [P]  T030 length limit · T031 wait rules · T032 AUTHORING · T033 request, GUIDE · T034 change list · T035 changed uses
        T036 canvas layout · T037 no edit list · T038 presets · T039 context, versions · T040 lane-common
G5 [P]  T050 holds and fit (T031) · T051 catalog-diff (T034, T035, T039) · T052 pack (T031, T034) · T053 previous snapshot
        T054 thumbnail (T036) · T055 status (T038) · T056 example tests (red) · T057 lane B22 · T058 trial · T059 lane E22 · T060 lane L22
G6 [P]  T070 export --preset (T036 to T038, T054, T055) · T071 updated project (T051, T053) · T072 to T075 seven examples (T052, T056)
        T076 real-FFmpeg helper (T037, T038, T054)
G7 [P]  T080 presets · T081 upright · T082 thumbnail · T083 talk, then listen                (written, not run)
G8      T090 npm run test:assembly, red to green
G9      T100 test-edit audit, lints → T101 lanes.md, PENDING-CI → T102 closing checks
        --- main loop: commit; B22 → (user) T22 → E22 → L22 → (user) CI ---
```

### SC → task map

| SC | Test or red case | Implemented by | Proven by |
|---|---|---|---|
| SC-001 | T020, T032, T033 | T020, T032, T033 | ORCH |
| SC-002 | T030, T032 | T030, T032 | ORCH |
| SC-003 | T010 | every task of G3 and G4 | ORCH |
| SC-004 | T056 | T072 to T075 | ORCH |
| SC-005 | T052 | T052 | ORCH |
| SC-006 | T032 | T032 | ORCH |
| SC-007, SC-008, SC-009 | T050 | T031, T050 | ORCH |
| SC-010, SC-033 | T031 | T031 | ORCH |
| SC-011 | T034 | T034 | ORCH |
| SC-012, SC-013, SC-015 | T035, T051 | T035, T039, T051 | ORCH |
| SC-014, SC-034 | T071 | T051, T053 | ORCH |
| SC-016 | T021, T052 | T021, T052 | ORCH |
| SC-017 | T022, T038 | T022, T038 | ORCH |
| SC-018 | T036 | T036 | ORCH |
| SC-019 | T011 | T036, T037 | ORCH |
| SC-020, SC-021 | T055, T070 | T025, T038, T055, T070 | ORCH |
| SC-022 | T032, T033 | T032, T033 | ORCH |
| SC-023 to SC-026 | T080 to T083 | T036, T037, T050, T054 | FFMPEG (T090) |
| SC-027 | T058 (rules) | T032, T033, T058 | lane T22 |
| SC-028 | T059 (rules) | T070, T059 | lane E22 |
| SC-029 | T060 (rules) | T050, T060 | lane L22 |
| SC-030 | none possible | none | PENDING-CI |
| SC-031 | T057 to T060 | the same | EVID |
| SC-032 | T074 | T074 | compliance reviewer |
| SC-035 | T053 | T053 | ORCH |
| SC-036 | T011, T070 | T070 | ORCH |

**FR → task.** FR-001, FR-002: T020. FR-003: T030. FR-004, FR-005, FR-006: T032. FR-007: T072 to T075. FR-008: T052. FR-009: T033. FR-010: T020. FR-011: T050. FR-012, FR-019: T031.
FR-013 to FR-018: T031, T050. FR-020, FR-021, FR-023 to FR-027: T051. FR-022: T034. FR-028: T053. FR-029, FR-035: T071. FR-030 to FR-032: T021, T052. FR-033, FR-052: T033. FR-034: T035.
FR-040 to FR-042: T022, T038. FR-043 to FR-049, FR-053: T070, T055. FR-050, FR-059: T011, T036. FR-051: T037. FR-055 to FR-058: T036. FR-060 to FR-064: T054, T070. FR-070, FR-072: rules 1 and 6, T102.
FR-071: T020. FR-073: rule 5.

---

## G1 — Start (sequential)

### T001 — Spec texts, phase base, line ends

**Files:** `specs/krate-demo-phase22/spec.md`; new `EV/records/start.md`; `.gitattributes`. **Text:** plan 0.1, 8.1.

1. `git status --porcelain -- apps/krate-demo` is empty, else `blocked` with the names.
2. Put R1 to R9 of plan 0.1 into the rows of `spec.md` that they name, in the plan's words. Nothing else in the spec changes and no requirement is relaxed.
3. `start.md`: exactly one line `## Phase base: <40 hex>` with `git rev-parse HEAD`; below it the changed and untracked files of `git status --porcelain` by name. They are not this
   phase's work and stay untouched.
4. `.gitattributes`: the two lines of plan 8.1, with a comment that names this phase.

**Verify:** `git check-attr eol -- apps/krate-demo/contracts/assembly/render-configuration.schema.json` prints `lf`; the same for a path below `tests/fixtures/assembly/default-export/`.
**Gate:** none.

---

## G2 — Fixtures of the phase base [P]

Both tasks run **unchanged** application code. Each script reads the phase base from `EV/records/start.md` and exits 2 when `git diff --quiet <phase base> -- apps/krate-demo/src` is not
clean. No later task writes these fixtures again.

### T010 — [P] Findings of every existing demo file

**Files:** new `EV/write-base-findings.mjs`, `tests/fixtures/validation/phase22-base-findings.json`, `tests/unit/existing-findings.test.ts`. **Proves:** SC-003. **Text:** plan 7.1, 7.2 row 003, PD26.

**Test first.** `existing-findings.test.ts`, red while the fixture is missing:
- one case per row of the fixture: the file exists, and `validateDemo` with the row's context gives exactly the row's list of (rule, path, severity), in order;
- "every source has rows": `authoring/examples/` (both plugins), `tests/fixtures/demo-files/` (rules included), `tests/fixtures/authoring/`, and `rounds/1/demo.json` of
  `specs/krate-demo/trials/2026-12-18-profundum-phase8-1` and `2026-12-25-profundum-phase16-1`, each with the `plugin-metadata.json` of its own record;
- "a planted difference": a row with one finding removed, compared in memory, is reported.

**Implement.** The script takes the paths from `git ls-tree -r --name-only <phase base>` of the two folders and adds the two trial files. It keeps every JSON file that some existing test
validates as a demo file. For each it stores path, context (snapshot path, and the members that the file's own test uses; for a rule fixture its folder's `context.json`) and
findings plus review items. Rows are sorted by path. It prints the number of rows and the paths it left out with the reason; quote them in the notes.

**Gate:** ORCH; EVID (`node --check`).

### T011 — [P] Texts of the default export and preview

**Files:** new `EV/write-default-export.mjs`, `tests/fixtures/assembly/default-export/**`, `tests/unit/assembly-default-unchanged.test.ts`. **Proves:** SC-019, SC-036 (schema bytes). **Text:** plan 7.1, 7.2 rows 019 and 036.

**Test first.** `assembly-default-unchanged.test.ts`, red while the fixture is missing:
- one case per project: `exportCommand` and `previewCommand` with the fake FFmpeg on the project that `buildAssemblyProject` makes. `assembly.json`, `preview-assembly.json` and
  `subtitles.srt` equal the fixture byte for byte after every hash in `files` is replaced by one fixed word;
- "planted changes": one wide placement moved by 2 px, and one cue's text, each make the comparison fail;
- "render-configuration.schema.json": the file in `contracts/assembly/` has the bytes of the copy.

**Implement.** The script and the test share one list of named projects, in a new module inside the fixture folder (`projects.ts`, no vitest import, so that plain Node runs it). The set is the one of
SC-019: a narrow and a tall editor (800 × 1035), a two-line section title, a narration of several cues, one `render-configuration.json` with 1280 × 720 and one with 2560 × 1440. Give
no project `actions` with sample values that T026's helper change could alter in a text. The schema copy comes from `git show <phase base>:<path>`. `README.md` there names the commit.
The script works in a folder from `fs.mkdtempSync` and deletes it by its full name.

**Gate:** ORCH; EVID (`node --check`).

---

## G3 — The shared surface (sequential)

All contracts, tables, barrels, pinned lists and common helpers. These tasks edit files that many later tasks read, so they run one after the other and first.

### T020 — The demo-file format: types, narration wait, rule rows

**Files:** `contracts/demo-file/demo-file.schema.json`, `contracts/demo-file/demo-file-contract.test.mjs` and its `fixtures/`; new `src/validator/demo-types.ts`; `src/validator/{types,rules}.ts`;
`authoring/FORMAT.md`; new `tests/helpers/type-table.ts`; `tests/unit/{format-doc,schema-findings,validator-registry,validator-tables}.test.ts`; new `tests/unit/demo-types.test.ts`.
**Proves:** FR-001, FR-002, FR-010, FR-071; SC-001 (enum, `FORMAT.md`). **Text:** plan 3.1, 3.10 (`FORMAT.md`), 4.

**Test first.**
1. `demo-file-contract.test.mjs`: each of the eight types is accepted; `fixtures/invalid/demo-type-unknown.json` holds a name that is still unknown; a `wait` with `untilNarrationEnds: true` is valid;
   `false`, `"true"` and the member on another action are refused.
2. `demo-types.test.ts`, "one table": the schema's enum equals the IDs of `DEMO_TYPES` in order; `DEMO_TYPES` equals the literal list of FR-001; the table of `FORMAT.md` equals it and names no length. A planted
   length, a missing row and a ninth enum value each fail.
3. `schema-findings.test.ts`: `allowed.values` is `DEMO_TYPES`.
4. `validator-registry.test.ts`: the three IDs with severity and phase of plan 3.1, `planCheck` and `constraint` null, `needsContext` false. The number 58 goes there, in `validator-tables.test.ts` and in
   `format-doc.test.ts`; each compares with `RULES` or with the list of IDs instead (rule 5).

**Implement.**
- `demo-types.ts` as plan 3.1 freezes it. `types.ts`: `demoType?: DemoType`, `wait` with `untilNarrationEnds?: true`.
- `rules.ts`: three rows; `trigger` and `fixHint` are written for authors and name no number. `narration_wait_missing` describes the talk-then-listen order. The comments that count rules say "see `RULES`".
- `FORMAT.md`: the `demoType` row; the table `| Type | What it is for |`; `### wait` with the meaning of FR-010 word for word and a short example; "Capture markers and
  narration" with the hold rule (wait of 300 ms after the voice, first narration wait decides, nothing earlier may still sound); three rows of the rule table with the registry's wording.
- `type-table.ts`: `typesInTable(markdown, heading)` gives the IDs and refuses a cell that names a length; T032 and T033 use it.

**Gate:** ORCH. Expected reds: the row "G3" of the table.

### T021 — The change report

**Files:** new `contracts/catalog/change-report.schema.json`; `contracts/catalog/catalog-contract.test.mjs` and its `fixtures/`. **Proves:** FR-031 (shape); SC-016 (schema). **Text:** plan 4, 4.3, PD12.

**Test first.**
1. `catalog-contract.test.mjs`, the change report: the example of plan 4.3 is valid; refused are version 2,
   no `pluginId`, an unknown member, an unknown `entity` or `change`, and a hash that is not 64 lower-case digits. The fixture counts follow the folders.

**Implement.** The change report's `$id` is
`urn:krate-demo:change-report:v1`; `changes` is closed with the enums of `ChangeEntity` (with `value`) and of the change words of `src/metadata/diff.ts`.

**Gate:** ORCH.

### T022 — Assembly contract, publishing contract, the five presets

**Files:** `contracts/assembly/assembly.schema.json`; new `contracts/assembly/publishing-preset.schema.json`; `contracts/assembly/assembly-contract.test.mjs` and its `fixtures/`; `src/assembly/schemas.ts`;
`tests/unit/assembly-schemas.test.ts`; new `publishing/{youtube,youtube-shorts,instagram-reels,square-post,web}.json`. **Proves:** FR-040 to FR-042; SC-017 (contract half). **Text:** plan 4.1, 4.2; spec FR-041 and its table of sources.

**Test first.**
1. `assembly-contract.test.mjs`: an assembly is valid with each of the five sizes, with 128000, 256000 and 384000, and with `format.editList: false`; refused are 192000, `editList: true` and 1080 × 1350.
2. The same file: each of the five presets validates; refused are a size with another shape, 192000, an unknown member (also `drawSubtitles`), version 2, an ID with a capital letter and a `readOn` that is no date.
3. `assembly-schemas.test.ts`: `publishingPresetProblem(value)` is null for a good preset; for a wrong shape its message names the shape and the allowed sizes, with the pointer.

**Implement.** As plan 4.1 and 4.2. `SCHEMA_FILES`, `AssemblySchemaId`, `publishingPresetProblem` in the form of `renderConfigurationProblem`. The presets have the values of FR-041; `source` holds the URLs and the reading date of the
spec's source table, and `note` says which values are choices of the spec. `render-configuration.schema.json` is not edited. Run `no-coordinates.test.ts`: `width` and `height` of an output size are no coordinate of a plugin
view; when the test's walk reaches the new schema, the member is listed like the one of the render configuration.

**Gate:** ORCH.

### T023 — Entry types and placeholders

**Files:** `src/narration/index.ts`, `src/metadata/diff.ts` (types only), `src/assembly/{index,constants,compositor}.ts`, `src/authoring/errors.ts`; new `src/assembly/thumbnail.ts` (placeholder);
`tests/unit/{interfaces,assembly-scaffold}.test.ts`. **Text:** plan 3.3, 3.4, 3.7, 3.8, 3.9.

**Test first.** `interfaces.test.ts`: the keys of `VideoCompositor` with `planThumbnail` and `renderThumbnail`; `SegmentFacts['narrationWait']`, `FreezeHold['place']`, `ChangeLine['name']`, `Format['editList']`, `AssemblyInput['publishing']`
and `StaleArtifact['key']` have exactly the plan's types. `assembly-scaffold.test.ts`: the operations of the compositor; `AAC_PRIMING_SAMPLES` is 1024 and `PUBLISH_WORK_DIR` is `publish/.work`.

**Implement** the declarations, all optional members as the plan writes them:
- `SegmentFacts.narrationWait`, `FreezeHold.place`; `ChangeEntity` with `'value'`, `ChangeLine.name`;
- `Format.editList`, `AssemblyInput.publishing`, the four kinds and `key` of `StaleArtifact`, `ThumbnailPlan`, `ThumbnailJob`, the two members of `VideoCompositor`; the two constants;
- `PackErrorCode` with `E_CHANGES_FROM`;
- `thumbnail.ts` with the frozen signatures `planThumbnail(input)` and `renderThumbnail(job, deps)` as placeholders (T054); `compositor.ts` calls them, so T054 does not touch it.

No behaviour changes: every existing test but the two named stays as it is.

**Gate:** ORCH.

### T024 — The command line

**Files:** `src/cli/{usage,run,help,export,export-pack}.ts`; new `src/cli/{catalog-diff,export-preset}.ts` (placeholders); `tests/unit/{cli,export-pack-usage,run-cli,export-pack-cli,assembly-inputs}.test.ts` (the last three only where they hold a usage or help text). **Text:** plan 3.6, 3.9.

**Test first.** `cli.test.ts` and `export-pack-usage.test.ts`:
- `catalog-diff a b` parses to `{ sub, oldSnapshot, newSnapshot, demos: [] }`; `--demo x --demo y` keeps the order; one file, three files, an unknown option and `--demo` without a value give exit 2 with `CATALOG_DIFF_USAGE`;
- `export p` as today, without a `preset` member; `export p --preset web` has `preset: 'web'`; `--preset` twice and without a value are usage errors. `EXPORT_USAGE` is `Usage: krate-demo export <projectDir> [--preset <id>]`;
- `export-pack p --out d --changes-from f` has `changesFrom`; without the option there is no such member; twice is a usage error;
- `HELP_TEXT` has a line for `catalog-diff` and the two options.

**Implement.** `CATALOG_DIFF_USAGE = 'Usage: krate-demo catalog-diff <old snapshot> <new snapshot> [--demo <demo.json>]...'`; `catalog-diff` is an `OwnCommand` of `run.ts`. `catalogDiffCommand(args, io)` handles the usage error and
is a placeholder after it (T051). An option that is parsed but not served yet is never ignored: until T070 and T052, `export --preset` and `export-pack --changes-from` throw the placeholder error and write nothing.
`export-preset.ts` exports the placeholder `exportPreset(ready, io)` with `ready: ReadyProject`.

**Gate:** ORCH.

### T025 — Four artifact kinds

**Files:** `src/project/{kinds,status}.ts`; `contracts/project/project.schema.json`, `contracts/project/project-contract.test.mjs` and its `fixtures/`; `tests/unit/{rules-table,manifest,capture-paths,not-recorded}.test.ts`.
**Proves:** FR-048 (last point), DS10. **Text:** plan 3.9 (`kinds.ts`, `status.ts`), PD19.

**Test first.**
- `rules-table.test.ts`: the hand table gets the four rows after `final-video`, with the paths and the one input list of plan 3.9 written out; key domain `publishing-preset`; `replay: false`; the table stays acyclic.
- `project-contract.test.mjs`: a manifest with the four keyed entries for `web` is valid; without a key it is refused. `manifest.test.ts`: the round trip covers the new kinds.
- `not-recorded.test.ts`: a project without a published entry has no line for any of the four kinds. A new case: with the four entries of `web` recorded, `status` lists exactly these, and no line for another preset.
- `capture-paths.test.ts` stays true for the new names.

**Implement** as plan 3.9: a `switch` over the key domain in `src/project/status.ts`; `publishing-preset` implies no key.

**Gate:** ORCH.

### T026 — Common test helpers

**Files:** `tests/helpers/{assembly-project,fake-ffmpeg}.ts`; new `tests/helpers/{old-hold-plan,type-demos}.ts`; `tests/unit/{assembly-project-helper,assembly-helpers}.test.ts`. **Text:** plan 7.1, C6, 3.8.

**Test first.**
- `assembly-project-helper.test.ts`: a recording at 44.1 kHz of a segment with an action at 1000 ms has `actions[].sample` 44100; its other samples are as before.
- `assembly-helpers.test.ts`: the fake names the calls of plan 3.8 `thumbnail`, `thumbnail probe` and `thumbnail decode`; the thumbnail call writes a file, the probe answers `mjpeg` and the canvas size. A render for `editList: false`
  writes a file with the boxes `ftyp`, `moov`, `mdat` and no `elst`; it is refused when one of `setts`, `-use_editlist 0` or `negative_cts_offsets` is missing. The default render's file and arguments are as before. The fake also finds the
  assembly at `publish/.work/assembly.json`. It still runs in plain Node (existing case).

**Implement.**
- `old-hold-plan.ts`: `planLiveHolds` and `judgeSegments` copied from `git show <phase base>:apps/krate-demo/src/narration/{holds,fit}.ts` with what they need, under the names `oldPlanLiveHolds`, `oldJudgeSegments`; the head comment says that it is a kept copy (SC-008).
- `type-demos.ts`: `typeDemo(type: DemoType | undefined, runMs: number, waits: 'used' | 'unused' | 'none'): DemoFile` for `example_synth`, with as many segments of 1000 to 120 000 ms as the run needs. `used`: a narration wait followed by a note; `unused`:
  one with nothing after it. Checked in `assembly-helpers.test.ts`: `typeDemo('short_feature_walkthrough', 121_000, 'used')` has 0 errors.
- `assembly-default-unchanged.test.ts` must stay green after the helper change.

**Gate:** ORCH. Expected reds: the row "G3" of the table, nothing else.

---

## G4 — Rules, documents and modules [P]

### T030 — [P] No length limit (user ruling of 2026-12-27)

**Files:** `src/validator/limits.ts`; `authoring/FORMAT.md` (the two numbers only); `tests/fixtures/demo-files/rules/duration_out_of_limits/`; the catalog fixtures that hold the two numbers; `tests/unit/{demo-types,validator-segments,validator-shapes,narration-holds,narration-fit}.test.ts` and any other test that pins 600 000 as the longest run. **Proves:** FR-003; SC-002. **Text:** plan 3.1, PD1.

**Test first.** `demo-types.test.ts`:
- "no length limit": `it.each` over `DEMO_TYPES` and no type with `typeDemo` at 1000, 601 000 and 7 680 000 ms: no finding about the length. A run and a target of 7 680 001 ms: `duration_out_of_limits`;
- `LIMITS.runDurationMsMax` and `LIMITS.targetDurationMsMax` equal `LIMITS.segmentsMax * LIMITS.segmentDurationMsMax`.

`narration-holds.test.ts`: a voice that lengthens a run from below 600 000 to above it gets its time; the `timeline_limit` case moves to the new number.

**Implement:** the two numbers. A test that pins the old one keeps its assertion at the new one; none is removed. `example-catalog.json` is written again by the builder, not by hand. The fixture of `duration_out_of_limits` passes the new maximum.
The row of `existing-findings.test.ts` for a file past the old maximum is named there (SC-003).

**Gate:** ORCH.

### T031 — [P] The narration wait in the validator

**Files:** `src/validator/{timeline,quality}.ts`; new `tests/fixtures/demo-files/rules/{narration_wait_not_quiet,narration_wait_too_short,narration_wait_missing}/{accept,reject,expect}.json`; new `tests/unit/narration-wait-rules.test.ts`;
`tests/unit/narration-hold-points.test.ts` (new cases). **Proves:** FR-012, FR-013 (hold points), FR-019; SC-010, SC-033. **Text:** plan 3.2, C4, C8, PD3 to PD5.

**Test first.**
1. `narration-wait-rules.test.ts`, "not quiet": a note, a ramp and a must-complete action that reach over the wait's end each give `narration_wait_not_quiet` at `/segments/<i>/actions/<j>`; the message holds the path of the note, ramp or action. A second
   narration wait that is not quiet has the finding too (R5). An action that ends exactly at the wait's end gives nothing.
2. "too short": an estimate equal to the first wait's end gives nothing; 1 ms more gives the warning at `/narration/<j>/estimatedDurationMs`. A second, later wait changes nothing.
3. "missing in an in-depth file": all eight types and no type, each with `typeDemo(..., 'none' | 'unused' | 'used')`. Exactly one warning at `/demoType` for the two in-depth types with `none` and `unused`; `report.valid` is true. None in any other combination, and none when a segment did not
   resolve.
4. `narration-hold-points.test.ts`: a marker at the wait's end does not replace the wait's point; with an action after the wait at the segment's last moment there are both the wait's point and the end; the wait as the last action gives the end only; a segment without
   the flag has the list of today.

**Implement** as plan 3.2 freezes it: `ResolvedAction.untilNarrationEnds` (written only when the file has it), `narrationWaitOf`, `hasUsedNarrationWait`, `firstRunningBefore` with `quietBefore` as `=== undefined` of it, `liveHoldPoints`, the two findings of `quality.ts`. The report's shape does not change.

**Gate:** ORCH.

### T032 — [P] `AUTHORING.md`: seven templates, talk then listen, two contract chapters

**Files:** `authoring/AUTHORING.md`; `tests/unit/authoring-doc.test.ts`; new `tests/unit/authoring-type-templates.test.ts`, `tests/fixtures/authoring/types/<demoType>.json` (seven). **Proves:** FR-005, FR-006, FR-031 (the text); SC-001 (`AUTHORING.md`), SC-006, SC-022 (the demands). **Text:** plan 3.10, 7.4; spec FR-005 (orders and step names), FR-006.

**Test first.** `authoring-type-templates.test.ts`:
- "how long": the general part says what FR-004 asks; no type's section names a shortest or a longest length, and a planted one fails;
- "the outlines": for each new type the step names are read from the numbered steps. The outline file validates with 0 errors under `presentationContext()` and has no `narration_wait_missing`. Its segment IDs equal the section's list, each starts with a step name, the order is
  the order of the steps and no step is missing. Planted: a step without a segment, two swapped segments;
- "the demands": the fixed sentence of plan 3.10 is in the five sections FR-005 names (in `feature_update` with its condition) and in none of `product_overview`, `preset_showcase`, `promotional_clip`; the explanation of a visible change stands once, before the first `###`. Planted: the sentence
  removed from `short_feature_walkthrough`, and added to `preset_showcase`;
- "talk, then listen": the general part has it with the 300 ms and says that other types may use it; the two in-depth sections name `untilNarrationEnds`.

`authoring-doc.test.ts`: every type has a section; "Not yet templated", its list and its case go; the planted missing section is a new type.

**Implement** as plan 3.10. General paragraphs come before the first `###` of `## Demo types`. "Short feature walkthrough" gets the sentence, and its outline says which page is shown before `filter.cutoff` and `osc.wave` change. `### Reading changes.json` stands under `## Reading catalog.json` and says that the
manual, not this file, explains a change. Only `example_synth` appears.

**Gate:** ORCH.

### T033 — [P] The request and the user guide

**Files:** new `EV/trial-rules.mjs`, `EV/trial-rules.test.mjs`; `GUIDE.md`; `tests/unit/guide-doc.test.ts`. **Proves:** FR-009, FR-033, FR-052; SC-001 (`GUIDE.md`), SC-022. **Text:** plan 3.10 (the request, character for character), 7.2 row 022, 7.4; spec "Rules of T22".

**Test first.**
1. `trial-rules.test.mjs`:
   - `REQUEST_LINES` joined equals the text of plan 3.10; `requestText(fields)` fills in the six fields and the two manual values and adds nothing;
   - `typeProblems(demo, { type, manualSha256 }, app)`: another `demoType`, a missing `provenance` member and, for an in-depth type, two segments with a used narration wait each give their one fixed sentence; three segments give none. `app` hands in `hasUsedNarrationWait`;
   - `changedCopy(snapshot)`, on `tests/fixtures/demo-files/profundum/plugin-metadata-presentation.json`: one parameter and one plugin preset are gone (from `authoring.presets` and `adapter.presets`), the version is lower, the bundle hash differs; `diffSnapshots(copy, original)`
     has exactly four lines: version, bundle, a parameter `added`, a plugin preset `added`; `readOldSnapshot` accepts the copy.
2. `guide-doc.test.ts`: request and paste sentence from `EV/trial-rules.mjs`, `seedProblem` still from Phase 16; the ten steps stay; `catalog-diff` joins the allowed commands; every command line parses; the table of eight types equals `DEMO_TYPES`, planted length
   included; the preset table equals `publishing/*.json`; `ROWS` as plan 7.2 row 022 lists them, with the order of the six regeneration steps. The request names no action type, no page, no control and no parameter change.

**Implement.** `trial-rules.mjs` is pure and starts nothing on import. `GUIDE.md` as plan 3.10 says: step 3, the request, visible changes, "After an update of the plugin", "Publish for a destination", the command list. Phase 16's `trial-rules.mjs` is not edited.

**Gate:** ORCH; EVID.

### T034 — [P] The change list

**Files:** `src/metadata/diff.ts`; `tests/unit/{metadata-diff,metadata-cli,metadata-command,metadata-presentation,metadata-references}.test.ts`. **Proves:** FR-021, FR-022; SC-011. **Text:** plan 3.4.

**Test first.** `metadata-diff.test.ts`:
- "each kind of change": two snapshots with one planted change of each kind of FR-021 and FR-022 give exactly the expected `ChangeLine`s in order and exactly the expected text; two equal ones give `no change`;
- one line each, with the right word: a moved value (`value changed: osc.wave: "Saw" 0.5 -> 0.75`), a renamed value, a relabelled element, a renamed plugin preset (`member` is `ID`, `id` is the new one);
- two values with exchanged numbers give two `changed` lines; an equal file hash on two removed presets gives no `renamed`; a pattern with other events says `events`, one with other texts `texts`; an element with another description has a `changed` line with that member.

The other four files change only where they hold the old `value names`, `element changed` or `pattern changed` texts.

**Implement** the table of plan 3.4 and `formatLine`. The member line `value names` goes.

**Gate:** ORCH.

### T035 — [P] Uses of changed entries

**Files:** new `src/metadata/changed-uses.ts`, `tests/unit/changed-uses.test.ts`. **Proves:** FR-024 (uses), FR-026, FR-034; SC-012 (uses and pointers). **Text:** plan 3.5, PD8, PD9.

**Test first.** With hand-written `ChangeLine`s of the frozen type and `example_synth` files:
- one case per row of SC-012's table and the row of R7 (a covered relation): the exact list of `ChangedUse` with segment ID, pointer, weight and line; the rows without a use give `[]`; the text-only pattern has weight `to_read`;
- a value line counts at a difference of 1e-6 and not at 2e-6; a `set_parameter` with a ramp and a sweep do not count as a value's use;
- a renamed parameter and a renamed plugin preset are found by the old ID in an old file and by the new ID in a new one;
- `to_read` also for `pageId`, `featureIds` and `references` with a `catalog` member;
- order: segment, pointer in file order, order of the lines; `changedDefaults` gives one entry per changed default; `isProse` over every entity and member of FR-034.

**Implement** as plan 3.5. The module is pure: it reads no file and starts nothing.

**Gate:** ORCH.

### T036 — [P] The canvas layout

**Files:** new `src/assembly/layout.ts`; `src/assembly/{constants,cues,text,timeline,build}.ts`; new `tests/unit/assembly-layout.test.ts`; `tests/unit/{assembly-scaffold,assembly-cues,assembly-text,assembly-canvas,assembly-build}.test.ts`.
**Proves:** FR-055 to FR-059; SC-018; keeps SC-019. **Text:** plan 3.7 with its table, 3.8 (last arguments of `assText`); spec FR-055, FR-056.

**Test first.** `assembly-layout.test.ts`:
- "upright places and roles": the table of plan 3.7 as literals, the enlarged 500 × 300 at (40, 700) and (40, 280), the bands of 240 and 160 px at the picture's edges, text middles 120 px above and 80 px below, space above and below equal or 2 px apart, cards centred, the four
  roles equal the literal table of FR-056;
- all six sizes of P15 SC-010 on the five canvases: the picture is whole, each side at most one pixel from its proportions; no text rectangle (one em per character, full line height) meets the picture or leaves the canvas, with titles of 1 and 128 characters, closing lines of 80 and a
  narration of 2000;
- on each canvas the cues joined give the cleaned narration, no line is longer than 42 or 27 characters, and the first start and last end of each narration equal those of the wide canvas;
- a wide canvas: roles and places equal the literals of P15.

`assembly-build.test.ts`: with `publishing: { audioBitRate: 384000 }` the format has that rate and `editList: false`; without it neither changes. `assembly-scaffold`, `-cues` and `-text`: the new import place and the fourth argument; every wide value stays.

**Implement** as plan 3.7: `layoutOf`, `fitWhole(video, area)` exported (T054 uses it), `placePicture` with unchanged values, `makeCues(..., limits)`, `layTexts` and `pictureOf` through the layout, `formatOf`. Export from `timeline.ts`
`contentFramesOf(recording: SegmentRecording, contentMs: number): { readonly frameOf: (ms: number) => number; readonly shown: (ms: number) => number }`, the arithmetic of `pictureOf` moved without a change. `assText` takes
`Pick<Assembly, 'font' | 'texts'> & { readonly format: Pick<Format, <the members it reads>> }`. The preview's canvas stays wide. `assembly-default-unchanged.test.ts` stays green.

**Gate:** ORCH.

### T037 — [P] A file without an edit list

**Files:** `src/assembly/{audio,graph,check}.ts`; new `src/assembly/mp4-boxes.ts`, `tests/unit/assembly-mp4-boxes.test.ts`; `tests/unit/{assembly-graph,assembly-check,assembly-loudness}.test.ts`. **Proves:** FR-051; the box facts of SC-020 and SC-023. **Text:** plan 1.1, 3.8 (first two parts), C2, PD13, PD14.

**Test first.**
- `assembly-mp4-boxes.test.ts`, on files built in the test: 32-bit sizes, a 64-bit size, size 0; `elst` in the first and in the second track are counted; `moov` before and after `mdat`; a cut file, a box longer than its parent and a `moov` over 64 MiB reject with `check_failed`.
- `assembly-graph.test.ts`: with `editList: false` the arguments hold `-bsf:a setts=duration=min(DURATION\,<n>-PTS)` with `n = totalSamples - 1024`, `-use_editlist 0` and `-movflags +faststart+negative_cts_offsets`; without the member the whole argument list equals today's literal.
- the encode call (`assembly-loudness.test.ts`): `-af atrim=start_sample=1024,asetpts=N/SR/TB` and the format's bit rate only with `editList: false`; today's arguments otherwise.
- `assembly-check.test.ts`: `the number of edit lists` and `the index` are judged only with `editList: false`; one planted `elst` and a late `moov` each give `check_failed` with these words. The default path does not read the boxes.

**Implement** as plan 3.8. All three parts hang on `format.editList === false`. The test sets the member by hand, so this task does not wait for T036.

**Gate:** ORCH.

### T038 — [P] Reading and applying a preset

**Files:** new `src/assembly/publishing.ts`, `tests/unit/publishing-presets.test.ts`. **Proves:** FR-040, FR-044, FR-048 (settings), FR-070; SC-017. **Text:** plan 3.9 (first block), PD21, 7.3 (last paragraph).

**Test first.**
- the five files of `publishing/` equal a table typed from FR-041; file name = `id`; shape = size; no file holds a name of a folder below `plugins/` (positive control: a planted name is found);
- `presetIds(dir)` in ordinal order, only `<id>.json`; `readPreset` in a temporary folder: no JSON, version 2, a broken shape, an unknown member, `drawSubtitles`, and an `id` other than the name each give `ok: false` with file, pointer and message; the version is judged before the schema;
- `publishedSettings`: `output`, `targetLufs` and `truePeakDbtp` from the preset, every other member from the project;
- `replacedMembers`: `targetLufs` and `output.frameRate` in the file give exactly two entries with both values, also when they are equal; none without such members;
- `publishedStale`: size, loudness and audio bit rate changed one at a time give all four kinds with the key and a reason that names the setting; nothing changed gives `[]`; `other_version` and `unreadable` give three entries (not the assembly) with that reason.

**Implement** the frozen signatures of plan 3.9 over `publishingPresetProblem`, `changedSettings` and `readAssembly`. `DEFAULT_PUBLISHING_DIR` comes from `import.meta.url`.

**Gate:** ORCH.

### T039 — [P] One context and one version comparison

**Files:** `src/cli/{validation-inputs,validate}.ts`, `src/validator/semantic-identity.ts`; `tests/unit/{validation-inputs-export,validator-identity}.test.ts` (new cases). **Text:** plan 3.6 (steps 2 and 4), PD11.

**Test first.** `validation-inputs-export.test.ts`: `contextOf(snapshot, sha256, runConfiguration)` equals the context that `readInputs` builds for the same project, member for member; `runConfigurationOf` is exported from `validation-inputs.ts` and behaves as in `validate-run-configuration.test.ts`.
`validator-identity.test.ts`: the exported `compareVersions('1.1.3.1', '1.10.0.0')` is negative, equal versions give 0, and a version with fewer parts compares as today.

**Implement.** A pure move: `readInputs` calls `contextOf`; `runConfigurationOf` moves from `validate.ts` unchanged; `compareVersions` takes two version texts and is used by the rule. All existing tests of `validate` stay as they are.

**Gate:** ORCH.

### T040 — [P] Helpers of the lane scripts

**Files:** new `EV/lane-common.mjs`, `EV/lane-common.test.mjs`. **Text:** plan 10 ("`lane-common.mjs`", "The run configuration"), 6.

**Test first.**
- the export list equals the names of plan 10; no `export *`; `RECORDS_DIR` and `SCRATCH_DIR` are this phase's; `phaseBase()` reads a planted `start.md` and throws for one with two lines;
- `runChild` and `runApp` give the child this phase's `TEMP` and `TMP` (read from a tiny Node child), also when the caller passes another `env`;
- `laneConfiguration()` returns the bytes of the committed Profundum run configuration; without `sessionStartKeys`, and for a file that `readRunConfiguration` refuses, it gives the exit-2 problem and starts nothing;
- `makeLaneProject(...)` calls `init`, writes the configuration, then `metadata`, in this order (injected runner).

**Implement** as plan 10. Files of Phase 16 and Phase 11 are imported, never edited.

**Gate:** EVID.

---

## G5 — Behaviour on top of the modules [P]

### T050 — [P] Holds, fit and the live plan of a narration wait

**Files:** `src/narration/{holds,fit}.ts`, `src/engine/narration-plan.ts`, `src/cli/import-voice.ts`; new `tests/unit/{narration-wait-plan,narration-wait-fit}.test.ts`; `tests/unit/{narration-holds,narration-fit,run-cli,import-voice-cli}.test.ts`.
**Needs:** T031. **Proves:** FR-011, FR-013 to FR-018; SC-007 to SC-009. **Text:** plan 3.3, C5, PD5 to PD7, 7.2 rows 007 to 009.

**Test first.**
1. `narration-wait-plan.test.ts`:
   - "five voices": the wait ends at 5000 ms; 4000, 4700, 4701, 9000 and 14 700 ms add 0, 0, 1, 4300 and 10 000 ms, and every action after the wait moves by exactly this time against the unheld compile. 14 701 ms: a misfit with the numbers and no hold. A second point before the wait: 2150 / 2150;
   - "the flag alone changes nothing"; the last segment also gets the 300 ms; two waits (the first decides); a marker at the wait's end; an action after the wait at the segment's last moment moves;
   - "1000 random segments": seeded; with a wait and a voice that fits, no action after the wait starts earlier than 300 ms after the voice's end; without one, plan and judgement `toEqual` `oldPlanLiveHolds` and `oldJudgeSegments`;
   - "a voice that is not current": every voice state but `current` gives `source: 'file'` and no hold.
2. `narration-wait-fit.test.ts`: every clause of SC-009. Logs with content start 48 000, at 44.1 kHz, with a live hold before the wait's end, and with a live action after the wait issued 40 ms late; 3000 ms missing give one freeze of 3000 ms at the recorded end with `place: 'narration_wait'`, 3001 ms give
   `needs_rerecording`; no freeze lies after the wait; `layPieces` has the held piece there; `layPluginParts` goes on no earlier than 300 ms after the voice; "the wait is the last action" (freeze at the content's end); "does not fit"; a log without the action throws.
3. `run-cli.test.ts`: the dry run's hold line says `at the end of a wait`. `import-voice-cli.test.ts`: `at the narration wait`; a freeze at the end still says `at the end`.

**Implement** as plan 3.3 freezes it. Every new branch needs `narrationWait`. The log's `timing.holdPoints` stays the full list. `apply-holds.ts` and `compile.ts` do not change.

**Gate:** ORCH.

### T051 — [P] `krate-demo catalog-diff`

**Files:** `src/cli/catalog-diff.ts` (replaces the placeholder); new `tests/unit/catalog-diff-cli.test.ts`. **Needs:** T034, T035, T039. **Proves:** FR-020, FR-021, FR-023 to FR-027; SC-012, SC-013, SC-015. **Text:** plan 3.6 steps 1 to 6, 3.11, PD10.

**Test first.** All inputs in a temporary folder:
- "one changed default": SC-012's first point in full: five files, two uses, one note, segments and pointers, exit 1; the file with the new `pluginVersion` is `valid`; with equal versions it stays `uses changes` and its line ends with the text of plan step 5; a changed description fails no file;
- the verdict column for every row of SC-012's table and the row of R7; prose lines start with `to read`;
- "a removed parameter": both files `invalid` with `unknown_parameter`, by name, exit 1; for an `invalid` file the uses are listed too;
- "old snapshot newer than new": a warning on standard error, compared as given, exit 0 without a demo file; no difference prints `no change`;
- "refused snapshots": no JSON, version 2 (both numbers), a broken shape, another plugin: exit 1 with file and reason. A demo file that is missing or no JSON: its reason, exit 1, and the next file is still judged;
- a `run-configuration.json` beside a demo file changes the result as `validate` would;
- "only reads": `listTree` of every input folder is equal before and after; `runtimeImportGraph('src/cli/catalog-diff.ts')` reaches none of `src/assembly/ffmpeg.ts`, `src/capture/seams.ts`, `src/host/launcher.ts`, `src/narration/decode.ts`.

**Implement** as plan 3.6. No lock, no project, no file written.

**Gate:** ORCH.

### T052 — [P] The pack: changes and type examples

**Files:** new `src/authoring/change-report.ts`; `src/authoring/{export,build-pack,examples}.ts`, `src/cli/export-pack.ts`; new `tests/unit/authoring-changes.test.ts`; `tests/unit/{authoring-examples,authoring-pack,export-pack-cli}.test.ts`.
**Needs:** T031, T034. **Proves:** FR-008, FR-030 to FR-032; SC-005, SC-016. **Text:** plan 3.6 (`export-pack`, "Examples"), 3.11, 4.3, PD12, PD24.

**Test first.**
1. `authoring-changes.test.ts`: with `--changes-from` the pack has `changes.json` after `catalog.json`; it validates against its schema; its lines equal `diffSnapshots` of the two snapshots, and `formatChanges` of them is what `catalog-diff` prints; both hashes and versions are right; no path of the machine is in it. Without the
   option there is no such file. `AUTHORING.md`, `FORMAT.md` and `demo-file.schema.json` have the same bytes in the packs of two plugins.
2. "a refused old snapshot writes nothing": no JSON, version 2, a broken shape, another plugin: exit 1, `E_CHANGES_FROM: <file>: <reason>`, `listTree` of the output's parent unchanged.
3. `authoring-examples.test.ts`, "type names", on planted trees: `type-preset_showcase.json` with another `demoType`, `type-unknown.json`, `type-short_feature_walkthrough.json`, and an in-depth file without a used narration wait are refused, each problem with the file's name. A good one is taken.
4. `export-pack-cli.test.ts`: a plugin without type examples gets its pack and exactly one line `no example for: <the seven types>`; with all seven there is no line.

**Implement** as plan 3.6. The report is built and validated in memory before anything is written. No type example is required for a pack.

**Gate:** ORCH.

### T053 — [P] The previous snapshot

**Files:** `src/cli/metadata.ts`; `tests/unit/metadata-command.test.ts`. **Proves:** FR-028; SC-035. **Text:** plan 3.6 (`metadata.ts`), R8.

**Test first.** `metadata-command.test.ts`, "previous snapshot", with injected `MetadataDeps`:
- a build of another version: `metadata/plugin-metadata.previous.json` has the old bytes, and the line `previous snapshot: metadata/plugin-metadata.previous.json` follows the change list; a third version replaces it with the snapshot that was current;
- the same version with another bundle hash: an existing previous snapshot keeps its bytes, none is made where there was none, the change is printed, the line is not;
- an old snapshot that cannot be read is not kept, and an existing previous snapshot stays;
- a write that fails leaves the snapshot, the plugin build and the previous snapshot as they were;
- `status` does not list the file, and the manifest has no entry for it.

**Implement** as plan 3.6: `writeFilesAtomic` takes `string | Uint8Array`; the previous snapshot is the first file of the same call; `PREVIOUS_SNAPSHOT_PATH` is a constant there, not a kind.

**Gate:** ORCH.

### T054 — [P] The thumbnail

**Files:** `src/assembly/thumbnail.ts` (replaces the placeholder), new `src/assembly/work-folder.ts`, `src/assembly/render.ts`; new `tests/unit/assembly-thumbnail.test.ts`. **Needs:** T036. **Proves:** FR-060 to FR-063 (unit half). **Text:** plan 3.8 (thumbnail), C9, R6, PD16 to PD18, PD23.

**Test first.** `assembly-thumbnail.test.ts`:
- frame: the middle of the longest content, the first of two equal ones, a content of one frame; `sourceFrame` equals `frameAt(startMs + contentMs / 2, rate)` at a rate of 30 and 60 and with a latency;
- title: on 1920 × 1080 a title in 2 lines of 24 uses 96, a longer one 64; on 1080 × 1920 72 and 48; on 1080 × 1080 3 and 5 lines; 128 characters fit on every shipped canvas and the joined lines are the whole title; an empty title gives `null` and a graph without text;
- picture: `fitWhole` in the lower three quarters, centred there; no text rectangle meets it;
- render, with the fake: the graph and the arguments are those of plan 3.8 as literals; no title is on the command line; probe and decode are made; a wrong size and a failed decode give `check_failed`, a stop gives `stopped`, a changed recording before or during the call `input_changed`; `outputPath` appears only after the
  checks.

**Implement** as plan 3.8. `requireInputs`, `changeFiles` and the `ffmpeg` helper move from `render.ts` to `work-folder.ts` without a change of their texts. `compositor.ts` already calls the two functions (T023). All existing render tests stay as they are.

**Gate:** ORCH.

### T055 — [P] `status` for published files

**Files:** `src/cli/{status,format-status}.ts`; new `tests/unit/publishing-status.test.ts`; `tests/unit/{assembly-status,status-format}.test.ts`. **Needs:** T025, T038. **Proves:** FR-048; the `status` points of SC-020. **Text:** plan 3.9 (`src/cli/status.ts`), C11, PD20.

**Test first.** `publishing-status.test.ts`. Projects from `buildAssemblyProject`, `publishingDir` in the temporary folder. A helper in the test builds the preset's assembly with the compositor (`publishing`), writes the four files and records them, so this task does not wait for T070:
- all four `current`; a preset that was never exported has no line;
- the preset's size, loudness and audio bit rate, one at a time, a changed title and a new recording: all four `stale`; a settings reason names the setting;
- an edited thumbnail, SRT and video are `modified`, a deleted thumbnail is `missing`, also when a setting changed at the same time;
- a second preset with unchanged settings stays `current` when the first is stale (kind **and** key are compared);
- `assembly.json` of another version or unreadable: it is `modified`, the other three `stale` with that reason;
- a broken preset file: exactly one line `the settings of publish/<id>/ were not checked: <file> at <pointer>: <message>`, and every other line as before.

`assembly-status.test.ts`: the default export's three kinds keep their rule.

**Implement** as plan 3.9. `statusCommand(args, io, deps: StatusDeps = {})`; `runCli` passes none.

**Gate:** ORCH.

### T056 — [P] The tests of the seven examples (red until G6)

**Files:** new `tests/unit/authoring-examples-types.test.ts`, `tests/fixtures/authoring/feature-update-source.json`; `tests/unit/{authoring-examples-profundum,authoring-pack-profundum}.test.ts`. **Proves:** the red cases of SC-004. **Text:** plan 7.2 row 004, 7.4, C7; spec FR-007, SC-004.

**Test only.** One `describe` per type, so that `npx vitest run tests/unit/authoring-examples-types.test.ts -t "<demoType>"` judges one file. Snapshot: `tests/fixtures/demo-files/profundum/plugin-metadata-presentation.json`.
- Every type: `type-<demoType>.json` exists; `demoType` equals the name; 0 errors, 0 warnings, 0 review items; the segment IDs start with the step names of its section in `AUTHORING.md`, in order.
- `full_feature_walkthrough`: the features of `featureIds` and those named in the closing narration are together the catalog's list, and none is in both. `preset_showcase`: at least four different plugin presets. In-depth types: at least three segments for which `hasUsedNarrationWait` is true. `feature_deep_dive`: a run of
  at most 150 000 ms.
- `feature_update`: `feature-update-source.json` holds `{ version, sentence, entry }`. This task writes it: it chooses a sentence of `plugins/profundum/CHANGELOG.md` that a parameter or a plugin preset of the snapshot shows, below a version not higher than the snapshot's. The sentence is found under that version's heading, and the example
  uses the entry. A planted sentence under another version fails.
- `authoring-examples-profundum.test.ts`: `TYPE_NAMES` beside `EXPECTED_NAMES`; the folder holds both. `authoring-pack-profundum.test.ts`: the pack with a schema has all seven; the one without has those type examples that use no presentation action, found by content.

Every red is an assertion about a missing file, never a load error of the test. **Gate:** ORCH, with the expected reds of the row "G5".

### T057 — [P] Lane B22: build and pack

**Files:** new `EV/lane-b22.mjs`, `EV/lane-b22.test.mjs`. **Needs:** T033, T040. **Proves:** SC-031 (B22). **Text:** plan 10 (B22), 6.

**Test first,** with injected seams and planted files, nothing started: exit 2 with the reason and no build when the machine is busy, a host runs, the tree is absent, an install switch is not OFF, `KRATE_PRESENTATION_API` is not ON, or the run configuration has no seed. A good run calls, in this order: the capped build
of `krate_demo_host` and `Profundum`, the warning check, `init`, the configuration, `metadata` twice, `export-pack` without and with `--changes-from` (old snapshot from `changedCopy`), `catalog-diff` with all seven examples. A build warning, a second `metadata` with a difference, a pack without
`changes.json` and a `changes.json` with other than four lines each fail their check.

**Implement** with `cappedBuild`, `warningCheck`, `readCache` and `cacheValue` of `P11/lane-b11-build.mjs`. The bundle is named by its full path below `build/krate-demo-probes/VST3/Release/`. Record: `EV/records/lane-b22/`.
**Deferred to the main loop at close:** `node specs/krate-demo-phase22/evidence/lane-b22.mjs`. **Gate:** EVID.

### T058 — [P] Lane T22: the trial script

**Files:** new `EV/trial.mjs`, `EV/trial.test.mjs`. **Needs:** T033, T040. **Proves:** SC-031 (T22). **Text:** plan 10 (T22); spec "Rules of T22".

**Test first,** on planted records; each fault fails its check and the same record without it passes:
- a file with another `demoType`; a file that passes in round 7 (round 6 passes); an edited reply; an in-depth file with two segments with a used narration wait (three pass), and the fixed sentence for it in the next message;
- `feature_update` without `oldSnapshot.origin`; a `changes.json` with equal versions, with another `from.snapshotSha256`, or of version 2;
- `start <type>`: `--old-snapshot` with another type is a usage error; a real old snapshot that is refused, of another plugin or not lower gives exit 2; a missing seed gives exit 2 and nothing started; an unknown type gives exit 2 with the seven names;
- the request in the record equals `requestText(...)` character for character.

**Implement** with `countTrial` and `extractJsonBlock` (`P8/lane-common.mjs`) and `runRound` (`P8/lane-t8-trial.mjs`) unchanged; used waits are counted with the application's `hasUsedNarrationWait` through `loadApp`. Commands: `start <type> [--old-snapshot <file>]`, `round <record> <reply file>`, `--check <record>`. Record folder:
`specs/krate-demo/trials/<date>-profundum-phase22-<type>-<n>/`. The script calls no model; the user pastes.
**Deferred to the user:** seven trials. **Gate:** EVID.

### T059 — [P] Lane E22: one project, three presets

**Files:** new `EV/lane-e22.mjs`, `EV/lane-e22.test.mjs`. **Needs:** T038, T040. **Proves:** SC-031 (E22). **Text:** plan 10 (E22); spec SC-023, SC-028.

**Test first,** on planted measures and records: a recording whose hash changed; a wrong size, shape, frame rate, loudness (1.1 LU off; 1.0 passes) and audio bit rate (over 5 %); an edit list; `moov` after `mdat`; a Reels file over 300 MB or 25 Mbit/s; a missing answer and a "no" each fail their check. A project whose
finished video is longer than the shortest `maxDurationMs` of the three presets, a recording that is not current and a preset that `readPreset` refuses give exit 2 before any export.

**Implement.** `run <kept project>`: `status` and length first, then a copy below `F:/tmp/krate-demo-phase22/`, the exports `youtube`, `instagram-reels` and `web`, the measures (ffprobe, `readMp4Facts` through `loadApp`, `loudnorm`), hashes of all recordings before and after. `judge` reads `EV/records/lane-e22/answers.json`. The
kept project is only read. No video goes into the record.
**Deferred to the main loop and the user at close:** `lane-e22.mjs run <kept project>`, then `judge`. **Gate:** EVID.

### T060 — [P] Lane L22: a real talk-then-listen recording

**Files:** new `EV/lane-l22.mjs`, `EV/lane-l22.test.mjs`. **Needs:** T031, T040. **Proves:** SC-031 (L22). **Text:** plan 10 (L22); spec SC-029.

**Test first,** on planted logs and assemblies: a first note 299 ms after the voice's end fails, 300 ms passes; a segment whose wait is followed by no note; a segment that was recorded with a misfit; a missing user answer and a "no". `run` gives exit 2 and starts nothing without the voice folder, without the seed in the project's own
`run-configuration.json`, or with a host running.

**Implement.** `prepare` (project, `type-feature_deep_dive.json` as `demo.json`, narration script), `run --voices <folder>` (import, run, export, measure from the execution log and the assembly), `judge`. The folder's path is replaced in every record line by the `redactor`. Texts say "the voice files".
**Deferred to the main loop on the user's desktop:** the three commands. **Gate:** EVID.

---

## G6 — The preset export, the updated project, the examples [P]

### T070 — [P] `export --preset <id>`

**Files:** `src/cli/export-preset.ts` (replaces the placeholder), `src/cli/{export,assembly-inputs}.ts`; new `tests/unit/publishing-export.test.ts`; `tests/unit/assembly-inputs.test.ts` (new cases). **Needs:** T036 to T038, T054, T055. **Proves:** FR-043 to FR-049, FR-051, FR-053, FR-064; SC-020, SC-021, SC-036. **Text:** plan 2.1, 3.9 ("the commands",
"Length", "Moves"), 3.11, PD15, PD17, PD22, PD25.

**Test first.** `publishing-export.test.ts`, with the fake FFmpeg and presets in the temporary folder. One case per point of SC-020, SC-021 and SC-036, and:
- "a file that cannot be replaced": `it.each` over the eight renames (four aside, four into place), each failing with `EPERM`, and over a first `record` that throws: exit 4, `write_failed` with the file's name, the earlier four files and `project.json` byte for byte unchanged; on a first export no published file is left;
- "the same refusals": a missing voice, a stale recording and a held lock for `export` and for `export --preset`: equal exit codes and lines, no FFmpeg call;
- "the default export leaves `publish/` alone", also with a broken `publish/<id>/assembly.json`; a preset export leaves `render/` and `media/subtitles.srt` alone;
- "exactly as long, one frame more": the refused case has the text of plan 3.9 with both lengths and the cards' share, exit 1, no FFmpeg call;
- unknown ID: exit 2 with one line `<id>: <destination>` per preset; a broken preset: exit 1 with `publishing/<id>.json at <pointer>: <message>`, nothing written, no lock left; an ID such as `../x` is an unknown ID and touches no path;
- order of the calls: thumbnail before video; the earlier `video.mp4` is moved aside first; both work folders and the lock are gone after success, failure and stop;
- "subtitles": `drawSubtitles: false` gives no text of the role `subtitle` in both assemblies and both SRT files; without the member both draw them.

**Implement** plan 2.1 and 3.9. `exportVideo` keeps the default path; the refusals and the narration track become two functions that both paths use. `assemblyInputOf` hands on `publishing`. `withAssemblyProject` reads the preset between parsing and the lock. The result lines end with `thumbnail: publish/<id>/thumbnail.jpg`. T055's test
helper stays as it is.

**Gate:** ORCH.

### T071 — [P] A project after an update of the plugin

**Files:** new `tests/unit/plugin-update-project.test.ts`. **Needs:** T051, T053. **Proves:** FR-029, FR-035; SC-014, SC-034. **Text:** plan 7.2 rows 014 and 034.

**Test only; the code is there** (rule 10: show the red with a planted snapshot in which the entry did not change). A project with two recorded segments, of which one uses the parameter; `metadataCommand` with injected `MetadataDeps` and a build of a higher version whose parameter has another default:
- `status`: the recordings of both segments are stale with the same state and reason, no changed entry is named; the output is the same after the previous snapshot is removed;
- the previous snapshot holds the old bytes; `catalog-diff --demo demo.json` names only the one segment and exits 1; a second `metadata` with the same build leaves the previous snapshot;
- "validate, run and status judge no change": `validate` of that file exits 0 with the warning `plugin_version_differs`; `run --dry-run` with the fake host accepts it.

A red that shows a defect of another task's file: `blocked` with the finding. **Gate:** ORCH.

### T072 — [P] Examples: product overview and promotional clip

**Files:** new `authoring/examples/profundum/{type-product_overview,type-promotional_clip}.json`. **Needs:** T032, T052, T056.

### T073 — [P] Example: full feature walkthrough

**Files:** new `authoring/examples/profundum/type-full_feature_walkthrough.json`. **Needs:** T032, T052, T056.

### T074 — [P] Examples: preset showcase and feature update, with the review

**Files:** new `authoring/examples/profundum/{type-preset_showcase,type-feature_update}.json`, `EV/records/examples-review.md`. **Needs:** T032, T052, T056.

### T075 — [P] Examples: feature deep dive and sound-design tutorial

**Files:** new `authoring/examples/profundum/{type-feature_deep_dive,type-sound_design_tutorial}.json`. **Needs:** T032, T052, T056.

**For each of T072 to T075 (part of the task).** **Proves:** FR-007; SC-004, for T074 also SC-032. **Text:** spec FR-005, FR-007, SC-004; the type's section in `authoring/AUTHORING.md`; `authoring/FORMAT.md`.
- **The failing test is T056's:** `npx vitest run tests/unit/authoring-examples-types.test.ts -t "<demoType>"`, red before, green after. The other examples' cases and the whole-folder cases are the gate's.
- The file is written against `tests/fixtures/demo-files/profundum/plugin-metadata-presentation.json`: `pluginVersion`, parameters, plugin presets, elements and features from there, facts about the sound from `plugins/profundum/docs/` with `references` in the form of the existing examples. No identifier is invented, no coordinate appears.
- 0 errors, 0 warnings, 0 review items. The segment IDs start with the template's step names, in order. Notes end inside their segment; a narration wait has nothing sounding at its end.
- T073: every catalog feature has its own segment in the order of the plugin's pages, or its name is in the closing narration as left out.
- T074: `preset_showcase` has at least four plugin presets and needs no parameter change. `feature_update` uses the entry of `tests/fixtures/authoring/feature-update-source.json` and says nothing that the changelog or the manual does not say. `examples-review.md` lists every narration sentence of it with the changelog line or the manual heading it rests on.
- T075: at least three segments with a narration wait and a note after it, in each file. `feature_deep_dive` runs at most 150 000 ms and is what lane L22 records, so its phrases are playable as they stand.
- The examples are not recorded here: that is lane L22 (one of them) and the user's work.

**Gate:** ORCH.

### T076 — [P] Helper for the real-FFmpeg cases

**Files:** new `tests/assembly-real/published.ts`. **Needs:** T037, T038, T054. **Text:** plan 7.2 rows 023 to 026.

`publishProject(spec: ProjectSpec, presetId: string, options?)` over the existing `project.ts` and `media.ts`, which it does not edit: it builds the assembly through the real compositor with `readPreset` and `publishedSettings`, writes it, renders thumbnail and video with the real tools in a folder from `useProject`'s temporary root, and returns the
assembly, the plan, both paths and the ffprobe answer. It has no `it`. Its red and its proof are the four tests of G7 in T090. No FFmpeg is started here.

**Gate:** ORCH (typecheck and lint cover it).

---

## G7 — The real-FFmpeg tests, written [P]

These cases are opt-in, off by default and in no gate. Each task writes its file and runs typecheck and eslint on it. It does not start FFmpeg: T090 runs them one after the other, alone. Every generated recording lies in the test's temporary folder. The bars are those of the SC rows and are never changed.

### T080 — [P] Presets from one set of recordings

**Files:** new `tests/assembly-real/presets.test.ts`. **Proves:** SC-023. One `describe` per point: ffprobe facts of `youtube`, `youtube-shorts`, `instagram-reels` and `web`; bit rate within 5 %; loudness within 1 LU and true peak at or under its limit; picture and sound within one frame of the assembly; 0 `elst` boxes and `moov` first, the default
export of the same project with more than 0 (C1); clicks within 16.7 ms at 30 and 60 fps, with the positive control `-use_editlist 0` alone, which fails at 30 fps. **Gate:** ORCH (typecheck, lint).

### T081 — [P] The upright picture

**Files:** new `tests/assembly-real/upright.test.ts`. **Proves:** SC-024. Decoded frames of `youtube-shorts` and `square-post`: each edge within 2 px of the placement; every pixel more than 8 of 255 from the background lies in the picture, the title band or the subtitle band (`changedPixels`). **Gate:** ORCH (typecheck, lint).

### T082 — [P] The thumbnail

**Files:** new `tests/assembly-real/thumbnail.test.ts`. **Proves:** SC-025. All five presets: a JPEG of the video's size; the frame number in it is the one of FR-061 (`readFrameNumber`); picture edges within 2 px; other drawn pixels only in the top quarter; with a title of 128 characters the lines of `text.ass` join to the whole title and each line's box holds drawn pixels. **Gate:** ORCH (typecheck, lint).

### T083 — [P] Voice, then sound

**Files:** new `tests/assembly-real/talk-then-listen.test.ts`. **Proves:** SC-026. A generated recording with a narration wait whose voice needs 2000 ms more; voice 440 Hz, the plugin's sound after the wait 3000 Hz; `readTone` at 3000 Hz in 10 ms windows: at least 60 dB under its later level from 10 ms after the wait's planned end to 300 ms after the voice, and within 1 dB of
the assembly's gain curve from 10 ms after its planned start. **Gate:** ORCH (typecheck, lint).

---

## G8 — Real FFmpeg, red to green (sequential)

### T090 — `npm run test:assembly`

**Files:** new `EV/records/test-assembly.md`; fixes only in `src/assembly/**`, `src/narration/fit.ts`, `tests/helpers/fake-ffmpeg.ts`, `tests/assembly-real/{published,presets,upright,thumbnail,talk-then-listen}.ts*` (defects of a test only) and the unit test that pins a corrected argument. **Proves:** SC-023 to SC-026.

1. Nothing heavy runs beside it. One file at a time, in the background, output in a log of the task's scratch folder: `npx vitest run --config vitest.assembly.config.ts tests/assembly-real/<file>.test.ts`. No tool call takes longer than 270 s.
2. Show that each new file can fail: one planted wrong value per file, reverted afterwards.
3. A red is fixed at its cause in `src/assembly/`. A fix that changes an argument or a formula first changes the unit test that pins it. A difference between the fake and the real FFmpeg is fixed in the fake too, with a case in `assembly-helpers.test.ts`. Then that file runs again, only that file.
4. When all are green, one full `npm run test:assembly`. When the single runs show that it takes more than about five minutes, it is deferred to the main loop with this command, and the record says so.
5. `test-assembly.md`: FFmpeg version, date, summary line, wall clock, and the measured values of each SC with their bars.

FFmpeg absent, or a result that only a changed bar could satisfy: **blocked**, with the numbers. **Gate:** ORCH.

---

## G9 — Integration (sequential, last group)

### T100 — Test-edit audit and repository lints

**Files:** new `EV/test-edits.md`.

1. The table `| File | Removed lines | Reason |` with one row for each file below `apps/krate-demo/tests` and `contracts/**/*.test.mjs` that exists at the phase base and lost a line; the number is the one of `git diff -U0 <phase base> -- <file>`. The reasons come from the tasks' notes and are checked against the diff. No row stands for a dropped or
   loosened assertion; one that does is a finding, and the task returns `blocked`.
2. From the repository root, last line quoted: `node tools/lint-serial-test-runs.js`, `node tools/lint-test-scope.js`, `node tools/lint-tidy-scope.js`. No C++ and no plugin changed, so `lint-odr.js` and the plugin lints are not reached.
3. No placeholder is left: no `not implemented yet (T0` in `src/`.
4. `.github/workflows/demo-ci.yml` needs **no change**: `orchestrator-windows` runs vitest, the contract globs (they cover `contracts/assembly/` and `contracts/catalog/`), the no-AI check and the name lint. Verify by reading the job and quote its steps. If a step does not reach a new test, stop: the file is outside the fence.

**Gate:** none of its own (the closing gate).

### T101 — `lanes.md` and PENDING-CI

**Files:** new `EV/lanes.md`. **Text:** plan 10, C10; spec "Lanes that need the user or the main loop".

One entry per lane, in the order B22, T22, E22, L22, CI: SC IDs, who runs it, what the user does first, the exact commands from the repository root, exit codes, the record file, what restarts it. It also holds:
- **B22:** the configure command of plan 10 in full, for a tree that is gone; close every host that has Profundum loaded; both install switches OFF.
- **T22:** the seven `start` commands; what the chat gets (pack, `manual.html`, request) and nothing else; at most five paste-backs; the old snapshot of `feature_update`.
- **E22:** the kept project below `F:/tmp/krate-demo-phase16/profundum/` or L22's project; the two questions to the user; `answers.json` is written from the user's words.
- **L22:** one voice file per narration entry in a folder outside the repository; desktop unlocked, notifications off, mouse and keyboard left alone; the question about the pace.
- **Rules shared by the lanes:** `node tools/clean-test-output.js --apply` must not run, and no Krate Demo phase is closed through the workflow, before E22 has passed.
- **`npm run test:assembly`:** agent-run, in no gate and not in CI; the main loop repeats it only when `src/assembly/` changed after T090.
- **Not needed:** pluginval, `tools/gen-screenshots.js`, clang-tidy, the CPU lane.
- **PENDING-CI:** SC-030. `demo-ci.yml` on the roadmap's one pull request, opened by the user: job `orchestrator-windows` for SC-001 to SC-022 and SC-033 to SC-036; job `native-windows` green without a change. The run's address goes into `EV/records/ci.md`. The path filter does not see a change that is only below `specs/`.

**Verify:** `node tools/lint-serial-test-runs.js` and `node tools/lint-test-scope.js` stay green. **Gate:** none of its own.

### T102 — Closing checks

**Files:** new `EV/records/closing.md`. No source change; a red is fixed by the closing gate's fixer in the file that owns it.

Run and quote the last line of each:
1. EVID, all scripts: `node --test "specs/krate-demo-phase22/evidence/*.test.mjs"`, 0 skipped; and `node --test specs/krate-demo-phase16/evidence/trial-rules.test.mjs`, unchanged and green.
2. `git diff --stat <phase base> -- plugins dsp tools .github apps/krate-demo/host apps/krate-demo/package.json apps/krate-demo/package-lock.json apps/krate-demo/contracts/assembly/render-configuration.schema.json` is empty for this phase's work; the files of `start.md` that were changed before are named apart. The list of
   `git diff --name-only <phase base>` with the untracked files lies in the tasks' **Files** lines.
3. The two phase-base fixtures have the bytes of G2.
4. The new files hold no user name, no machine name and no path of a user folder.
5. **PENDING-CI:** SC-030, copied from `lanes.md`. **Deferred lanes, run by no agent:** B22, T22, E22, L22, each with its command.
6. What the main loop commits together: the demo-file schema, `demo-types.ts`, the rules, `FORMAT.md` and `AUTHORING.md` (FR-071, PD27).
7. The agents' scratch folders below `F:/tmp/krate-demo-phase22/` are gone, each deleted by the task that made it. `F:/tmp/krate-demo-phase16/` is untouched.

**Gate:** the closing gate. Expected reds: none.

---

## Notes for the comply step

- Until the lanes have run, SC-027 to SC-029 are `pending-lane` and SC-030 is `pending-ci`. SC-031 proves the scripts' rules, not a lane's claim.
- SC-023 to SC-026 are read from `EV/records/test-assembly.md`. They run again only when `src/assembly/` or `src/narration/fit.ts` changed after T090.
- SC-032 is the reviewer's own reading of `EV/records/examples-review.md` against `plugins/profundum/CHANGELOG.md` and the manual.
- **Phase 25** edits the rule table, the catalog schema, `FORMAT.md`, `AUTHORING.md` and the examples too. Whichever phase is built second takes the other's rows as they are and writes `example-catalog.json` and the documents' tables again from the code.
- Proposal of the spec that stays open for the user's review: the bar of five paste-back rounds. The user confirmed the values of FR-041 and ruled out fixed lengths on 2026-12-27.
