# Tasks: Krate Demo Phase 25, Later MIDI Actions

**Spec:** `specs/krate-demo-phase25/spec.md` (DS1 to DS14, FR-001 to FR-019, FR-030 to FR-059, SC-001 to SC-023; T002 adds
FR-020, FR-021 and SC-024). **Plan:** `specs/krate-demo-phase25/plan.md` (§0 corrections C1 to C10 and texts S1 to S10,
§3 module design 3.1 to 3.18, §4 contracts, §6 safety, §7 test plan, §8 build and order of work, §10 lanes, §11 risks R1 to
R15, §12 PD1 to PD20). **Roadmap:** `specs/Krate-demo-roadmap.md` Phase 25.
**Date:** 2026-12-26. **Branch:** `feat/krate-demo`. HEAD at writing: `54852d58b`.
**Status:** DRAFT task list. Nothing implemented. **Platform:** Windows only.

**THE APPLICATION CONTAINS NO AI.** No task adds a model call, a speech service, an MCP server or a network call.

Abbreviations, as in the plan: `KD/` = `apps/krate-demo/`, `EV/` = `specs/krate-demo-phase25/evidence/`.

---

## How to read this file

- Groups run in order. A group marked **[P]** runs its tasks at the same time. Each of its tasks creates new files, or edits
  existing non-barrel files that no other task of the group touches (the rule of Phases 10, 12 and 14). The file lists are
  pairwise disjoint within each group.
- Every shared line (three CMake source lists, barrels, shared type files, pinned export lists) is written by G2. After G2
  no task edits a `CMakeLists.txt` or an `index.ts` barrel.
- A task is the executor's binding instruction: files, the failing test to write first, the implementation, the gate. Where
  `plan.md` holds a signature block, a table, a JSON shape or a PD, the task names it and **that plan text binds the task as if
  copied here**, as amended by the corrections below. The same holds for each SC a task proves: every bullet of the spec row
  and of the plan §7.1 row becomes an assertion. A task never changes an FR or an SC.
- **Canonical order: failing test, implement, zero warnings, tests pass.** G2 freezes every cross-module signature with a
  compiling placeholder. TypeScript: `notImplemented('T0xx')`, where a call may not happen yet, or today's behaviour.
  C++: a comment `PLACEHOLDER(T0xx)` and a neutral return value. A task writes its test first; the red is an assertion, a
  placeholder or a missing file, **never a crash, a hang or a compile error**. Every wait in a C++ case has the file's guard
  time and a `REQUIRE`.
- **A [P] task that owns C++ cannot build** (rule 8). It writes the case first, names in its notes the assertion that fails
  against the placeholder, then implements. The group's gate compiles and runs both.
- Paths are relative to `apps/krate-demo/` unless they start with `specs/`, `EV/`, `tools/`, `plugins/`, `extern/`, `build/` or
  `.github/`.
- **No probe. No new C++ executable**, so no scan root and no clang-tidy script changes (`tools/affected-tests.js:49`,
  `tools/tidy-changed-files.js:40`, `tools/run-clang-tidy.ps1:88`). **No `editor.uidesc` change**, so no XSLT. A task that
  finds it needs one: STOP AND SURFACE.
- Never commit, never push, never trigger CI. The main loop commits; the user opens the one roadmap pull request.

### Preconditions the main loop meets before the build stage

1. `spec.md`, `plan.md` and `tasks.md` of this phase are committed. `specs/INDEX.md` may be modified; an untracked
   `macos.txt` is tolerated and never touched.
2. Phases 16, 17 and 18 are closed: all three change files that this phase changes (R11; correction 11).
3. `build/krate-demo-probes/VST3/Release/Profundum.vst3` is the bundle of lane B16. T040 needs it and builds no Profundum target.
4. No other workflow, build or gate uses this tree while the build stage runs.

### Dispatch instructions (read before converting this file into groups)

- **`native_targets`:** `krate_demo_host`, `KrateDemoFixture`. **`test_targets`:** `krate_demo_host_tests`,
  `krate_demo_fixture_tests`. **`plugins_touched`:** EMPTY. Never a product plugin bundle target.
- **`args.build_tree`:** `dir` = `build/krate-demo-probes`, `configure` =
  `"C:/Program Files/CMake/bin/cmake.exe" -S . -B build/krate-demo-probes -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DSMTG_CXX_STANDARD=20 -DVSTWORK_BUILD_TESTS=ON -DVSTWORK_BUILD_KRATE_DEMO_PROBES=ON -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF -DGIT_EXECUTABLE="C:/Program Files/Git/cmd/git.exe"`.
  No `args.gate_prefix`: no `profundum_tests` in this phase.
- **Parallel groups:** G3, G7 and G8 are `parallel=true`. G1, G2, G4, G5, G6 and G9 are sequential.
- **Gate lanes per group**, chosen from the files: G1: none (files under `specs/` reach no lane). G2 and G3: ORCH and NATIVE.
  G4: NATIVE. G5, G6, G7, G8: ORCH. G9: the closing group, every lane the phase touched with TOOLING, `lint-odr` and
  clang-tidy. Tasks whose files are only under `specs/` run their own checks and quote the last lines.
- **Commits:** G6, G7 and G8 are step 6 of plan §8.5. **The main loop commits them as one unit** and never a part of them.
- **Planned stops** (the task returns **blocked** and writes nothing further): T001 (dirty tree, Phase 16 open, an install switch
  ON, an unexpected name hit); T040 (the Profundum snapshot differs outside `/midi` and `/build`, R8; the bundle's SHA-256 is
  not the one of T001, R9); any task that needs a frozen signature changed (rule 7), a path outside rule 1, or a change to an
  existing test that neither plan §7.4 nor correction 9 allows.

### Rules every task obeys (a task that breaks one is defective)

1. **Scope fence.** Only these paths change in the build stage:
   - `contracts/{host-protocol,demo-file,plugin-metadata,catalog,execution}/**`; `authoring/{FORMAT,AUTHORING}.md`;
     `authoring/examples/profundum/**` (new files only);
   - `host/CMakeLists.txt`, `host/tests/CMakeLists.txt`, `fixture-plugin/tests/CMakeLists.txt` (T004 only); `host/src/**`,
     `host/tests/**`, `fixture-plugin/src/**`, `fixture-plugin/tests/**` as listed per task;
   - `src/{host,metadata,validator,authoring,engine}/**`; the temporary `src/placeholder.ts`;
   - `tests/unit/**`, `tests/helpers/**`, `tests/host-real/**`, `tests/fixtures/{demo-files,authoring,metadata}/**`;
   - `.github/workflows/demo-ci.yml` (T081 only); `specs/Krate-demo-roadmap.md` (T002 only, one line);
     `specs/krate-demo-phase25/**`.

   **Never:** `plugins/`, `dsp/`, `cmake/`, `extern/`, root `CMakeLists.txt`, root `tests/`; `package.json`, any lockfile, any
   tsconfig, `eslint.config.mjs`, any `vitest*.config.ts`; `contracts/host-protocol/host-protocol.lock.json`;
   `contracts/presentation/`; `tools/`, `.claude/`; other phases' `specs/` folders; `src/{capture,narration,project,assembly}/`.
2. **Never the user's real setup.** A plugin is loaded from `build/krate-demo-probes` by explicit path, never from a system VST3
   folder. No test writes to a system plug-in folder, `ProgramData` or the user's settings. C++ cases redirect settings with
   `tests/test_helpers/scoped_settings_dir.h` or `ProfundumSettingsScope`; Node commands that load a plugin run through
   `runWithProfile` (`specs/krate-demo-phase11/evidence/test-profile.mjs`). Test projects live in `os.tmpdir()` through
   `tests/helpers/temp-dir.ts`. Agent scratch: one new folder of your own below `F:/tmp/krate-demo-phase25/`; gate logs go to
   `F:/tmp/gate/`.
3. **Deleting.** Never with a wildcard. Never a file or folder you did not create. You delete only your own folder, by its full
   name. No task of this list needs a tracked file deleted: the obsolete ones are moved (T003, T050).
4. **Never a lane that needs the user or the main loop.** No agent builds a product plugin bundle, runs pluginval, a screenshot
   generator, a CPU or pacing case, a recorder, a real editor window, `krate-demo run` against a real host, an authoring
   trial or a lane script (other than `node --check` and its `.test.mjs`). Hidden cases `[.]`, `[performance]`,
   `presentation-fixture.test.ts` and the case "spec B-13" are never run by an agent.
5. **No AI, no network.** No `fetch`, `node:http(s)`, `node:net`, `node:tls`, `node:dgram`, `node:dns` or WebSocket. No new
   dependency. No plugin name in `src/` or `host/src/`. **No ParamID above the adapter:** not in the snapshot's `midi`
   member, the catalog, a finding, the execution log or an engine type (FR-041, FR-048).
6. **Zero warnings.** `npm run typecheck`, `npm run lint`, MSVC, clang-tidy. A suppression needs its reason on the same line. No
   `.skip`, `.only`, `.todo`, `skipIf` or `runIf` in `tests/unit/`. Never a digest over float samples.
7. **Frozen signatures.** After G2 every signature of plan §3 and of T004's and T005's lists is frozen. Private helpers in a
   task's own files are free. A needed change is STOP AND SURFACE, never an edit of another task's file.
8. **One heavy job at a time.** A [P] task never builds C++, never runs `npm ci` and never the whole suite. It runs only light
   commands on its own files: `npx tsc --noEmit -p tsconfig.json`, `npx eslint <its files> --max-warnings 0`,
   `npx vitest run <its test files>`, `node --test <its .mjs>`. An error in a sibling's file is noted, not fixed. A sequential
   task may run one capped build (`-- -m:2 /nr:false`) and the gate command of the NATIVE lane. No tool call over 270 s.
9. **Threads.** Plan §3.17 binds. Every call into the plugin's controller goes through `PluginUiCalls` on the UI thread. Code that
   `runAudio` reaches allocates nothing, locks nothing, throws nothing and does no I/O.
10. **Version first.** Every reader of a contract file reads the version alone and refuses an unknown one by name before Ajv runs.
    Every schema stays closed at version 1. Every new member is optional, and a document written before this phase stays valid.
11. **Name check (ODR).** Before adding a class or struct: `grep -rnwE "(class|struct) <Name>" dsp plugins apps/krate-demo tests`;
    before an exported TypeScript name: `grep -rnw "<Name>" src tests` in `apps/krate-demo`. Only the task's own declaration or
    a hit that T001 accepted.
12. **Byte-stable files.** New text files are UTF-8 without a byte order mark, LF, one final newline.
13. **Never hide a red.** No assertion is weakened, no time limit raised, no workload cut. An existing test changes only as plan
    §7.4 and correction 9 allow, and the notes list each changed assertion with its FR.

### Lanes (referenced by every task)

- **ORCH**, from `apps/krate-demo`: `npm run typecheck`, `npm run lint`, `npx vitest run`, `npm run test:contracts`,
  `npm run check:no-ai`, `npm run check:plugin-names`.
- **NATIVE**: the capped build of `native_targets` and `test_targets`, `node tools/check-build-warnings.js <log>`, then
  `node tools/run-gate.js --share 4 --bin build/krate-demo-probes/bin/Release --filter '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' krate_demo_host_tests krate_demo_fixture_tests`,
  and `node --test apps/krate-demo/host/tests/host-source-rules.test.mjs`.
- **TOOLING**: YAML parse of a changed workflow, `lint-serial-test-runs`, `lint-test-scope`, `lint-tidy-scope`.
- **HOST-REAL** (opt-in vitest, real host and fixture, no window). No gate runs it; T040 and T080 do, by plan §8.4.
- **Lanes no agent runs:** B25, W25 and CI, registered in `EV/lanes.md` by T082.

### Corrections to the plan made in this list (binding; no FR or SC changes, every assertion kept)

1. **Widening `MidiForm` reaches more files than plan step 4 names.** `src/engine/pieces.ts` (the exhaustive switch in
   `rebasedMidi`, and `audibleIntervals`), `src/engine/compile.ts` (`dry.notes`) and `src/engine/segment.ts` (the log's `midi` list) do
   not compile without edits. T005 makes them: the real `control` and `program` branches in `rebasedMidi`, and an
   `isNoteEntry` filter at the other three places. No file of today behaves differently.
2. **`midi_controller_test.cpp` becomes five files**, so that the cases can be written at the same time. Case names, tags and
   assertions of plan §7.1 stay:

   | File in `host/tests/` | Cases | Task |
   |---|---|---|
   | `midi_mapping_test.cpp` | `KrateDemoHost_ReadsMidiMapping`, `KrateDemoHost_MappingChangeRepublished` | T012 |
   | `midi_upload_test.cpp` | `KrateDemoHost_RefusesUnmappedControllers` | T013 |
   | `run_table_test.cpp` | `KrateDemoHost_RunKeepsItsParameterIndices`, `KrateDemoHost_StoppedProgramKeepsOrder` | T014, T030 |
   | `midi_delivery_test.cpp` | `KrateDemoHost_DeliversControllers` | T015, T030 |
   | `midi_return_test.cpp` | `KrateDemoHost_ReturnsControllersOnEveryEnd` | T030 |

   The search in the compile database (plan §8.2) covers all five, `midi_mapping.cpp` and `fixture_midi_test.cpp`.
3. **`process_loop.cpp` in two tasks.** T014 (index table, flush, applying the four kinds) and T030 (tracker, return, replies). The
   assertions that need the return go into the cases with T030, so G3 has no expected red.
4. **The refusal of the two types is asserted in `midi_test.cpp` only** (`:223-235`). `schedule_test.cpp` names no controller type and
   does not change for that reason.
5. **Step 6 runs as three groups.** The workflow gates every group, so G6 and G7 have a list of expected reds. The step is still one
   unit for the commit. The SC-023 cases are written by T071, the task that makes them green, and not in 6a.
6. **`AUTHORING.md`'s table of catalog members changes with the catalog schema** (T062), because `authoring-doc.test.ts` compares the two.
   Its prose is T071.
7. **A pure module `src/validator/controllers.ts`** holds the ordering, `from`, the pedal and the neutral facts of plan §3.11 and
   §3.12. It is written and tested in G3 without the resolver. `timeline.ts` re-exports `ResolvedController`, so plan §3.11's import
   path holds. The module knows no rule ID and no message.
8. **`FORMAT.md`'s report example prints the SHA-256 of `example/plugin-metadata.json`** (`authoring/FORMAT.md:1671`, `:1680`). The
   hand-written `midi` member changes it, so T040 updates those two values. Plan §7.4 does not name this.
9. **Existing files that change beyond plan §7.4**, each only as stated:

   | File | Change | Task |
   |---|---|---|
   | `tests/unit/{interfaces,host-api-types,engine-api-types}.test.ts` | new exports and members in the pinned lists | T005 |
   | `tests/unit/{engine-pieces,validator-report}.test.ts` | literals of `ResolvedSegment` gain `controllers: []`; the note rows go through `isNoteEntry` | T005 |
   | `tests/unit/{engine-fake-host,engine-segment}.test.ts` | the new return type of `panic()` | T005 |
   | `contracts/catalog/fixtures/valid/example-catalog.json` | written again from the builder, as `authoring-pack.test.ts` compares it | T062 |
   | `contracts/{catalog,plugin-metadata,execution,demo-file}/*-contract.test.mjs` | fixture lists and lists of optional members grow | the task that changes the schema |

   `tests/unit/rules-table.test.ts`, which plan §7.4 lists for the count of 60, is about the project's artifact kinds and pins no rule
   count. It does not change. **Any other existing test** that goes red only because it pins a closed list, a count or a version that an
   FR of this phase extends may be extended by the task that causes it: entries are added, no assertion is removed or loosened, and
   the notes name file, lines and FR. A double or helper that only lacks a new member may be adapted in the same way. Anything
   else is a planned stop.
10. **The obsolete rule folder is moved, not deleted.** T050 moves the four files of
    `tests/fixtures/demo-files/rules/midi_type_not_supported/` into `rules/midi_control_unavailable/`, one `mv` per file by its full
    name; T060 gives them their content. `validator-rules.test.ts:125` allows no folder without a registry rule.
11. **The tree is newer than the plan (main loop, 2026-12-27).** The plan's line numbers are the tree at `9dcc58d6e`. Phases 17 and 18 and
    the editor fixes came after it: `766d9eddb`, `4ee029324`, `322bdeb9b`, `51870870e`, `69311ba74`, `089fc1c0c`, `2bf77e472`, `7ffd2ef21`,
    `1dc43ed35`, `099c8ffe3` and `14502f541`. None of the eleven touches `host/src/`. Rules for every task:
    - **Find code by its name.** When a cited line does not fit, read the old text with `git show 9dcc58d6e:<path>` and find it in today's file.
    - **Keep what they added:** `coveredElements` / `coveredWhileExpanded` (`src/metadata/{types,sidecar,generate,presentation-check,presentation-refusal,diff}.ts`,
      `src/validator/{presentation-state,presentation-walk,semantic-host,rules,tables}.ts`, `src/authoring/{catalog,complete}.ts`,
      `src/engine/{compile,segment,presentation-tracker}.ts` and their schemas), and `soundExpected` with `audibleWindowMs` 0
      (`src/engine/{segment,pieces}.ts`, `src/capture/`, `contracts/execution/run-configuration.schema.json`).
    - **`soundExpected` asks for notes only.** A segment with controllers and no note expects no sound, as SC-014 says for the audible interval.
    - **The fixture plugin has new suites** (`fixture-plugin/tests/fixture_conformance_*`, `fixture_state_test.cpp`, `fixture_schema_test.cpp`). T010's
      five hidden parameters leave them green; a pinned count or list there is extended by T010 under the last paragraph of correction 9.
    - **Seraphis is the second product plugin** in the test data: `tests/fixtures/demo-files/seraphis/`, `authoring/examples/seraphis/`,
      `tests/unit/{authoring-examples,authoring-pack,validator,metadata}-seraphis*.test.ts`, `tests/host-real/metadata-seraphis.test.ts`. It has no MIDI
      mapping: its `midi` member has two empty lists, the six actions are not supported in its catalog, and it gets no new example file (spec FR-052).
      T001 stores its snapshot and reports too, T040 generates its snapshot again, T073 adapts its pack test.
12. **Rulings during the build (main loop, 2026-12-27).**
    - **T011:** the two readers need private accessors in `ProcessLoop` (`livePointsWaiting`, `stopRequested`), beside `slateLogOverflow`. The main
      loop added them to `process_loop.{h,cpp}` and filled in `host_test_access.cpp`. `livePointsWaiting` is called only while a run processes.
    - **`validator-midi.test.ts`:** its helper read a constant that T016 removes. The main loop put the same text there as a literal; the assertion
      is the same. T050 and T060 go on from that.
    - **The change report compares the `midi` member** (`src/metadata/diff.ts`, `tests/unit/metadata-diff.test.ts`, task T040). Without it a new
      mapping prints "no change". Entity `midi`, member `controllers` or `programs`, change `added` when the old snapshot has no `midi` member, else
      `changed`, compared on the canonical JSON of the list; failing test first. No existing line changes.
    - **Ramps and `blockSize` (T016's note):** the calls of `expandMidi` in `src/engine/{compile,pieces}.ts` (T070) and `src/engine/segment.ts` (T063) pass no
      `blockSize` and would throw on a controller ramp. Each passes it, or hands over the note forms only. T070 and T063 test it with a ramp.
    - **Timeouts under load (the user, 2026-12-27: the machine is busy with other work).** The user's own test suites can run beside a gate. A case whose
      **only** failure is a timeout (`Test timed out in`) is run again alone, its whole file, once. When the file passes alone, the gate reports the case under
      "load" with both durations and counts it green. When it fails alone, or fails with anything but a timeout, it is a real red. No time limit is raised,
      no test is changed for it, and the user's processes are never stopped. Measured at G6: 339 s and 1 timeout, then 188 s and none, on the same code.

### Expected reds, by gate (for the gate reporter)

| Gate after | Expected red, by file | Green from |
|---|---|---|
| G2 to G5 | none | |
| G6 | `validator-rules.test.ts` (only `SC-001 pedal_not_released`, `SC-001 midi_control_unavailable`, `SC-001 controller_not_returned` and the cases that walk all rule folders), `report-text.test.ts`, `validator-tables.test.ts`, `catalog-complete.test.ts`, `authoring-catalog.test.ts`, `authoring-doc.test.ts`, `authoring-examples.test.ts`, `authoring-examples-profundum.test.ts`, `authoring-fixtures.test.ts`, `authoring-pack.test.ts`, `authoring-pack-profundum.test.ts`, `authoring-presentation.test.ts`, `export-pack-cli.test.ts`, `workflow-chain.test.ts`, `pack-schema.test.ts`, `authoring-examples-seraphis.test.ts`, `authoring-pack-seraphis.test.ts` | G7 or G8 |
| G7 | `report-text.test.ts` (the three new rules' texts), `authoring-examples.test.ts`, `authoring-examples-profundum.test.ts`, `authoring-fixtures.test.ts`, `authoring-pack.test.ts`, `authoring-pack-profundum.test.ts`, `authoring-presentation.test.ts`, `export-pack-cli.test.ts`, `workflow-chain.test.ts`, `authoring-pack-seraphis.test.ts` | G8 |
| G8, G9 | none | |

A listed file may be green already. Each listed red must come from a missing rule fixture, a missing catalog kind or a missing example
file. Any other red, a crash, a hang, a type error or a warning is a real red.
Two files are missing from the rows above; "Defects found" at the end of this file names their four cases and the gate each is green from.

---

## Dependency overview

```
G1 (seq)  T001 start record + reports before       T002 spec texts, roadmap line
G2 (seq)  T003 host protocol contracts   T004 native scaffold   T005 orchestrator scaffold
G3 [P]    native:  T010 fixture plugin   T011 test double   T012 mapping + snapshot   T013 upload checks
                   T014 run table, flush, apply            T015 log fields + delivery cases   T021 lane B25 + its hidden cases
          TS:      T016 expandMidi   T017 adapter   T018 metadata   T019 controllers.ts   T020 MidiIndex
          scripts: T022 snapshot-diff   T023 lane W25 script
G4 (seq)  T030 tracker, return, replies   T031 allocation case, compile database
G5 (seq)  T040 HOST-REAL metadata, snapshots, pins   T041 reports-before test
G6 (seq)  T050 demo-file schema, action kinds, registry, FORMAT.md mirror
G7 [P]    T060 midi rules   T061 resolver + timeline rules   T062 tables, catalog, completeness, AUTHORING table
          T063 execution log + cleanup   T064 start values   T065 quality rules
G8 [P]    T070 compile, pieces, holds   T071 prose of both documents   T072 pinned report texts
          T073 Profundum examples   T074 the two test trees   T075 host-midi.test.ts   T076 W25 demo files
G9 (seq)  T080 HOST-REAL run   T081 CI steps   T082 lanes.md + PENDING-CI   T083 closing checks
```

The native and the TypeScript track share only the protocol contract of T003, so they run side by side in G3. G4 is one file
(`process_loop.cpp`) and its cases.

## SC to task map

| SC | Task(s) | SC | Task(s) |
|---|---|---|---|
| 001 | T013, T014, T015, T030 | 013 | T073, T074 |
| 002 | T010, T011, T012 | 014 | T063, T064, T070 |
| 003 | T011, T012, T014 | 015 | T075, T080; CI |
| 004 | T013 | 016 | T003, T018, T050, T062, T063 |
| 005 | T011, T030 | 017 | T021; B25 |
| 006 | T031 | 018 | T023, T076; W25 |
| 007 | T016, T017 | 019 | T021, B25; static part T083 |
| 008 | T001, T041; again after G8 | 020 | T021; B25 |
| 009 | T060, T061, T065 | 021 | T081; CI |
| 010 | T019, T061 | 022 | T002 |
| 011 | T018, T040, T062, T074; CI | 023 | T071 |
| 012 | T050, T071 | 024 | T014, T030 |

---

## G1: Phase start (sequential)

### T001: Start record, name check, the reports before the change

**Files:** new `EV/records/start.md`, `EV/store-reports-before.mjs`, `EV/store-reports-before.test.mjs`,
`EV/records/reports-before/**`. **Needs:** nothing. **Proves:** first half of SC-008; prepares FR-052.

1. `git status --short`: clean but for precondition 1. `git log --oneline 9dcc58d6e..HEAD -- apps plugins tools .github` names
   exactly the eleven commits of correction 11 (the plan's line numbers are the older tree). Another commit: STOP.
2. Record `## Phase base: <40-hex HEAD>` as a line of its own, `node --version`, and the lines `KRATE_PRESENTATION_API` (ON),
   `VSTWORK_COPY_TO_VST3_FOLDER` (OFF), `VSTWORK_INSTALL_PRESETS` (OFF) of `build/krate-demo-probes/CMakeCache.txt`. An install switch
   that is ON: STOP. A missing tree: configure it with the dispatch command.
3. Phase 16 is closed: quote the status lines of `specs/krate-demo-phase16/evidence/lanes.md`. One that is open and builds or
   records something: STOP. The item that waits for the CI run of the roadmap pull request is no stop.
4. Record the SHA-256 of the built `Profundum.vst3` and `Seraphis.vst3` modules and compare them with
   `specs/krate-demo-phase18/evidence/records/lane-b16-profundum/result.json` and `lane-b16-seraphis/result.json` beside it. A difference: record it, and take the present file as
   this phase's reference (T040 and B25 compare with it, R9).
5. Name check, rule 11, for `MidiMapping`, `ControllerKind`, `ControllerTracker`, `ReleaseReport`, `ReturnedParam`,
   `TestDoubleAssignment`, `TestDoubleUnit`, `TestDoubleMidiCall`; and `ControllerType`, `WireControllerEntry`, `WireMidiEntry`,
   `ReturnedController`, `ReleaseSummary`, `PluginMidi`, `SnapshotMidi`, `MidiEntry`, `MidiIndex`, `ResolvedController`. A hit of a
   class, struct or exported type: STOP.
6. **Reports before.** Failing test first, `store-reports-before.test.mjs` (`node --test`, temporary folders): the script refuses with
   exit 2 and writes nothing when the target folder exists; the index entry of a planted demo file holds path, SHA-256, snapshot name
   and the needed context; `rules/midi_type_not_supported/` is left out. Then the script by plan §7.3, and **run it once**, before any
   other file of the phase changes. Quote its last line and the number of reports.

**Gate:** none. Quote the outputs in the record.

### T002: The ten texts of the spec, the Decisions-log line

**Files:** `specs/krate-demo-phase25/spec.md`, `specs/Krate-demo-roadmap.md` (one line below Q15, `:96`).
**Needs:** T001. **Proves:** SC-022 (FR-057); FR-020, FR-021 and SC-024 exist.

**Check first (red):** a search for `**FR-020**`, `**FR-021**` and `**SC-024` in `spec.md` finds no definition, and the roadmap has no
line of FR-057. **Work:** put S1 to S10 of plan §0.1 at their places, word for word. Update the ID ranges in the spec's own header when
it states them. The roadmap line, dated, directly below the Q15 entry, states all four parts of FR-057: Q15 covers parameter actions
only; a controller may be ramped whatever its target's flags are; this is a reading taken under the user's blanket approval of
2026-12-25 and not a specific ruling; the user can still overrule it. Nothing else in either file changes.
**Check after:** the same search finds each once; `git diff --stat` names two files; quote the line. **Gate:** none.

---

## G2: Scaffold (sequential)

### T003: Host protocol contracts

**Files:** `contracts/host-protocol/{schedule-upload,transport-panic,process-stop,plugin-listParameters,host-capabilities,host-ready,common}.schema.json`,
`contracts/host-protocol/host-protocol-contract.test.mjs`, `contracts/host-protocol/fixtures/**`, `src/host/errors.ts`,
`tests/unit/host-profile.test.ts`. **Needs:** T001. **Proves:** SC-016 (protocol); FR-005, FR-008, FR-010, FR-011 (contract).

**Failing test first**, in `host-protocol-contract.test.mjs` with new fixtures:
- valid: one upload with all four new kinds (the example of plan §4.2); panic and stop replies with and without
  `returnedControllers`; `plugin.listParameters` with a full `midi`, with two empty lists and without the member; `host.ready` and
  `host.capabilities` with the six kinds and an empty `unsupported`; the documents of today, unchanged; the error -32023;
- `control-change.json` and `pitch-bend.json` move (one `mv` each, full names) from `invalid/schedule-upload/` to
  `valid/schedule-upload/` and lose `$rejectedAt`; the four new invalid files of plan §7.4 with their `$rejectedAt`; `REQUIRED_INVALID` (:66)
  names those four;
- more invalid ones: `controller` on a `pitchBend` entry, `midi.controllers[]` with `controlChange` and no `controller`,
  `returnedControllers` with a third member, the mixed capability list that exists today (unchanged file);
- the lock file has 34 methods and 11 notifications and is byte-equal to HEAD.

**Implementation:** plan §4.2 row by row and §4.3. `src/host/errors.ts` gains `controller_not_mapped` and, written in full,
`olderHostError(hostVersion: string, what: string): HostAdapterError` with name `unsupported_event_type` and the text of plan §3.8.
`host-profile.test.ts` reads the first branch of the new `oneOf` until T050. **Gate:** ORCH.

### T004: Native scaffold

**Files:** `host/CMakeLists.txt` (list; `KRATE_DEMO_HOST_VERSION` 0.4.0, `:41`), `host/tests/CMakeLists.txt`,
`fixture-plugin/tests/CMakeLists.txt`; new `host/src/midi_mapping.{h,cpp}`, `host/src/controller_tracker.h`; edited headers
`host/src/{plugin_ui_calls,plugin_session,parameter_dump,schedule,errors,host_log,host_methods}.h` as they exist; edited
`host/src/{errors,plugin_ui_calls,plugin_session,parameter_dump,schedule,capacity_ledger,process_loop,host_log,host_methods}.cpp` (only what
the declarations need to compile); `host/tests/{test_double_plugin.h,test_double_plugin.cpp,host_test_support.h,host_test_access.cpp}`;
`host/tests/{dump_test,slate_drawn_test}.cpp`; `host/tests/host-source-rules.test.mjs`; new, with one comment line each,
`host/tests/{midi_mapping_test,midi_upload_test,midi_delivery_test,midi_return_test,run_table_test}.cpp` and
`fixture-plugin/tests/fixture_midi_test.cpp`. **Needs:** T003. **Proves:** nothing alone; FR-008 (version).

**Failing test first:** `slate_drawn_test.cpp:169,:177` expect 0.4.0; `host-source-rules.test.mjs`: `getMidiControllerAssignment` and
`getUnitByBus` in `UI_CALL_NAMES` with a plant each, `controller_tracker.h` in `AUDIO_LOOP_FILES` (plan §3.1). The `dump_test.cpp:237` call
takes the new `publish` signature.

**Implementation:** every signature of plan §3.1 to §3.5 and §3.16, each body neutral and marked `PLACEHOLDER(T0xx)`:
- `midi_mapping.h` complete; `readMidiMapping` returns an empty mapping; the pure functions return 0; `midiToJson` two empty lists (T012);
- `PluginUiCalls`: the three virtual calls, answering false (T012); `DumpSnapshot` with the five new members (vectors filled by T012);
  `ParameterDump::publish(mapping)`; `PluginSession::rebuildDump()` (does what the pair does today) and `rereadMidiMapping()` (T012);
- `schedule.h`: the eight kinds, the new members, `isPoint` and `isController` written in full, `UploadContext::runDump`, and the header
  comment with the new order of checks. The parser still refuses the four kinds as `unsupported_event_type` (T013);
- `controller_tracker.h`: the class with `canTrack` false, `releaseAll` empty (T030); `RunResources` does not use it yet;
- `errors.{h,cpp}`: `ControllerNotMapped`, -32023, in full;
- `host_log.h`: kinds 9 and 10 with their names; the pack and unpack functions of `transition` (kind 2 bits, controller 8, channel 4,
  number 14) as `constexpr`, in full, with a `static_assert` round trip and the 64-byte `static_assert`; `recordFields` writes nothing for
  them yet (T015);
- switches over `Kind` and `AudioLogKind` stay exhaustive without a `default`;
- the double: the structs, options and handle members of plan §3.16, stored and not yet answered (T011); `livePointsWaiting` and
  `stopRequested` declared, returning 0 and false (T011).

**Gate:** NATIVE (one capped build of your own before returning). Every case of today green, zero warnings.

### T005: Orchestrator scaffold

**Files:** new `src/placeholder.ts`, `src/metadata/midi.ts`, `src/validator/controllers.ts`; edited
`src/host/{midi,protocol,types,index,adapter}.ts`, `src/metadata/{types,index}.ts`, `src/validator/{catalog,timeline}.ts`,
`src/engine/{compile,pieces,segment,cleanup,apply-holds}.ts`; `tests/helpers/{fake-host-core,fake-engine-host,scripted-capture}.ts`; the T005
rows of correction 9; `tests/unit/host-midi.test.ts` (types only). **Needs:** T003. **Proves:** nothing alone; prepares FR-012 to FR-015, FR-041.

**Failing test first:** the pinned lists of `interfaces`, `host-api-types` and `engine-api-types` with the new names; in
`engine-fake-host.test.ts`, `panic()` answers `{ notes, controllers: [] }`.

**Implementation:** no file of today behaves differently.
- `midi.ts` and `protocol.ts`: the types of plan §3.7; `isNoteEntry` in full; `expandMidi` returns `readonly WireMidiEntry[]` and calls
  `notImplemented('T016')` for the two new form kinds; event types are refused as today;
- `types.ts`, `index.ts`: `ReturnedController`, `ReleaseSummary`, `PluginMidi`, `StopSummary.returnedControllers`, the two new methods of
  `HostAdapter`. `adapter.ts`: `panic()` gives the new shape with an empty controller list; `pluginMidi` and `setProgram` are
  `notImplemented('T017')`;
- `metadata/types.ts`: `SnapshotMidi` (the shape of plan §4.4) and `Snapshot.midi?`. `metadata/midi.ts`: `snapshotMidi` as `notImplemented('T018')`;
- `validator/catalog.ts`: `MidiEntry`, `MidiIndex`, `CatalogIndex.midi`, for now `{ known: false }` with empty lists (T020);
- `validator/controllers.ts`, declared here, bodies `notImplemented('T019')`; the resolver does not call them yet:

```ts
export interface ResolvedController { /* plan §3.11, verbatim */ }
/** One movement as the walk collects it, in file order. `eventIndex` is -1 for an action. */
export interface ControllerMovement {
  readonly path: string; readonly actionIndex: number; readonly eventIndex: number; readonly channel: number;
  readonly startMs: number; readonly endMs: number; readonly to: number; readonly entry: MidiEntry;
}
export interface ControllerClear { readonly path: string; readonly actionIndex: number; readonly atMs: number }
export function resolveControllers(movements: readonly ControllerMovement[], clears: readonly ControllerClear[]): readonly ResolvedController[];
export interface PedalTarget {
  readonly target: number; readonly channels: ReadonlySet<number>;
  readonly intervals: readonly { readonly downMs: number; readonly upMs: number | null; readonly pressedBy: string }[];
  /** How the last movement leaves it; `lifted_in_group` is case C3 with the time of that group. */
  readonly end: { readonly state: 'up' | 'down' } | { readonly state: 'lifted_in_group'; readonly atMs: number };
}
export function pedalTargets(controllers: readonly ResolvedController[], midi: MidiIndex): readonly PedalTarget[];
export function soundsUntil(noteOffMs: number, channel: number, releaseMs: number, segmentEndMs: number, pedals: readonly PedalTarget[]): number;
/** Neutral facts, no rule ID and no message. Paths as plan §3.12's table. */
export type ControllerFact =
  | { readonly kind: 'pedal_down_at_end' | 'away_at_end' | 'past_end' | 'overlap' | 'ramp_at_clear' | 'away_at_clear';
      readonly path: string; readonly controller: ResolvedController; readonly other?: ResolvedController };
export function controllerFacts(controllers: readonly ResolvedController[], pedals: readonly PedalTarget[],
  clears: readonly ControllerClear[], segmentEndMs: number): readonly ControllerFact[];
```

- `timeline.ts`: `ResolvedSegment.controllers` (always `[]` for now), `clears[].kind` with `'program_change'`, the re-export.
  `apply-holds.ts` passes `controllers` through unchanged (T070);
- `engine`: correction 1. `compile.ts`: `CompiledSegment.dry.controllers`, always `[]` (T070). `cleanup.ts` only compiles against
  `ReleaseSummary`; its text stays (T063);
- helpers: `fake-host-core.ts` answers the six kinds or, with an option `olderHost`, today's two and no `midi` member; an option
  `midi` scripts the member of `plugin.listParameters` (default: two empty lists); the replies of panic and stop carry
  `returnedControllers`, scripted by an option, default empty. `fake-engine-host.ts` and `scripted-capture.ts`: the new shapes, a recorded
  `setProgram`.

**Gate:** ORCH. `npm test` has the same number of green cases as before, plus the new ones.

---

## G3: Host, adapter, metadata and pure validator modules [P]

A [P] task does not build C++ (rule 8). Group gate: ORCH and NATIVE.

### T010: Fixture plugin

**Files:** `fixture-plugin/src/{fixture_ids.h,fixture_controller.h,fixture_controller.cpp,fixture_processor.h,fixture_processor.cpp}`,
`fixture-plugin/tests/fixture_midi_test.cpp`; `host/tests/{load_test,param_test,dump_test}.cpp` (the count pins only).
**Needs:** T004. **Proves:** FR-051; the fixture half of SC-002.

**Failing test first:** `KrateDemoFixture_MapsControllersAndPrograms` `[krate-demo][fixture]`: the five parameters of plan §3.15 with ID,
title, exact flags, step count, unit and default; `getMidiControllerAssignment` over 16 channels x 130 controllers equals the table (CC 7
to Gain; channel 15 and bus 1 false); `getUnitByBus` true with unit 1 on channels 0 to 14 only; a program point sets the processor's gain to
`kProgramGains[p]` for all 8 programs; the controller shows program and Gain together; `getState` bytes for given Gain and Bypass are the
bytes of today. Pins: `load_test.cpp:69,:110`, `param_test.cpp:437`, `dump_test.cpp:104` 2 to 7, and `dump_test` still checks every field of every
parameter.
**Implementation:** plan §3.15. `kFixtureSchemaRevision` and the state format do not change. No install rule. **Gate:** NATIVE.

### T011: Test double and test access

**Files:** `host/tests/{test_double_plugin.h,test_double_plugin.cpp,host_test_support.h,host_test_access.cpp}`. **Needs:** T004.
**Proves:** nothing alone; the instrument of SC-002, SC-003, SC-005, SC-024.

**Failing test first:** the cases that read the double are T012's and T014's and fail without it. In your notes, name for each new member the
assertion that needs it.
**Implementation:** plan §3.16. The two optional interfaces are answered by the controller's `queryInterface` only when their option is
set. Each call of either is recorded with its name and thread role, under the handle's lock. `setParams` changes the list the controller
answers from then on. The processor's received record keeps ID, value, offset and block of each point, as today. `livePointsWaiting` and
`stopRequested` read atomics and never lock. No signature of the header changes beyond T004's. **Gate:** NATIVE.

### T012: Mapping, published snapshot, capabilities

**Files:** `host/src/midi_mapping.cpp`, `host/src/{plugin_ui_calls,parameter_dump,plugin_session,component_handler,host_methods}.cpp`,
`host/tests/midi_mapping_test.cpp`. **Needs:** T004. **Proves:** SC-002, SC-003 (with T010, T011, T013, T014); FR-001 to FR-004, FR-008,
FR-011, FR-055.

**Failing test first**, by the two rows of plan §7.1:
- `KrateDemoHost_ReadsMidiMapping`: the fixture and five doubles as sections; the `midi` member compared as JSON; `midi_mapping` log lines
  counted per ID with reason `not_in_dump` and `read_only`; the double without an event input is asked nothing; every recorded call has
  role `Ui` and both names occur;
- the pure functions over tables: all 128 and all 16384 numbers; exact for the default number, 0 and the largest number, else within
  1e-9 of the SDK function; a default of 0.5 gives 8192; program 0 gives 0.0 and the last 1.0;
- `KrateDemoHost_MappingChangeRepublished`: upload A, `setMidiMapping`, `restart(kMidiCCAssignmentChanged)`, wait for `plugin.restart`, upload B:
  A reaches the old parameter and B the new one; `unhandled` has no such flag.

**Implementation:** plan §3.1, §3.2 and §3.6. `rebuildDump()` replaces the pair at its three places. `capabilities` declares the six
kinds. The dropped IDs are one `HostLog::line` each (C5), written after the mapping is read, never per channel. **Gate:** NATIVE.

### T013: Upload checks and the ledger

**Files:** `host/src/{schedule,capacity_ledger}.cpp`, `host/tests/{midi_upload_test,midi_test}.cpp`. **Needs:** T004.
**Proves:** SC-004; the upload half of SC-001; FR-005, FR-006.

**Failing test first:** `KrateDemoHost_RefusesUnmappedControllers` on the fixture, a table of (entry, error name, path): each number one step
outside its range (controller 128, value -1 and 128, 16384, program -1, channel 16), an unmapped controller, each kind on channel 15,
program 8 with data `{min: 0, max: 7}`; `controller_not_mapped` carries `{kind, controller?, channel}`; 31 points of Gain in one block, mixed
from `param` and CC 7, accepted and 32 refused with `block_capacity_exceeded`; after each refusal the received record is empty.
`midi_test.cpp:223-235`: the refusal of the two types becomes refusals of this table (correction 4).
**Implementation:** plan §3.3 without the `process_loop` bullets. `dumpIndex` of every point entry comes from `runDump` when there is one:
-1 for an unknown `param`, a refusal with the text "new since this run started" for a controller or program. **Gate:** NATIVE.

### T014: Process loop, part one: index table, flush, applying

**Files:** `host/src/process_loop.cpp` (and `process_loop.h` only for private members, when it has them), `host/tests/run_table_test.cpp`.
**Needs:** T004. **Proves:** SC-024 (the `param` part and FR-021); the delivery of SC-001; FR-004, FR-007 (counters), FR-020, FR-021.

**Failing test first:**
- `KrateDemoHost_StoppedProgramKeepsOrder` on the fixture, by plan §7.1: Gain 0.9, capture; program 5, capture: the component state holds
  Gain 0.375; Gain 0.6, capture: it holds 0.6. Then a start: the first block holds every held value once;
- `KrateDemoHost_RunKeepsItsParameterIndices`, first part: in a run, `setParams` with a longer list in another order,
  `restart(kParamTitlesChanged | kMidiCCAssignmentChanged)`, `plugin.listParameters` answers the new list; after it one `param` entry, one
  `param.set` and one CC 1 entry reach the ParamID that was sent; CC 2 on the new parameter is refused with `controller_not_mapped`; after a
  stop and a start it is accepted.

**Implementation:** plan §3.5, "One index table per run", "Values set while stopped" and "Applying". `revalidateLocked` and `checkQueueLocked` treat the
new kinds by their resolved `id` (§3.3). Leave the call to the tracker out with the comment `PLACEHOLDER(T030)`: this is the one agreed
place. Do not touch `releaseNotes`, the release ring or the replies. **Gate:** NATIVE, with `state_test`, `preset_test` and `cycles_test` unchanged (R15).

### T015: Log fields and the delivery cases

**Files:** `host/src/host_log.cpp`, `host/tests/midi_delivery_test.cpp`. **Needs:** T004. **Proves:** SC-001 (with T010, T012 to T014); FR-007.

**Failing test first:** `KrateDemoHost_DeliversControllers` by the row of plan §7.1: 4 block sizes x 3 rates, unpaced; every kind at the
first, a middle and the last sample of a block; exactly one point per entry, sample difference 0, right ParamID; exact values for 0, the
default and the largest number, else 1e-9; 20-value streams on IDs 3 and 5; 0 mismatches and 0 dropped; one log line per entry and every
field for one entry of each kind; "one sample, one target" in both upload orders: the two points arrive at one offset in upload order. The
clause about the panic after it is T030's.
**Implementation:** `recordFields` for kinds 9 and 10 exactly as the two JSON lines of plan §3.5. The four kinds are named `controlChange`,
`pitchBend`, `channelPressure`, `programChange`; `controller` is written for `controlChange` only. **Gate:** NATIVE.

### T016: `expandMidi`

**Files:** `src/host/midi.ts`, `tests/unit/host-midi.test.ts`. **Needs:** T005. **Proves:** SC-007 (ramps); FR-012; FR-006 (order).

**Failing test first**, "SC-007 …": ramps of 10, 333 and 60000 ms at the four block sizes of the spec row against
`rampPoints(start, from, value, length, blockSize)` rounded; an equal neighbour is left out and the end point always kept; every value a
whole number in range; a ramp without `blockSize` is a `RangeError`; `play_events` with `controlChange` and `pitchBend`, each missing member
and each number one step outside refused as `value_out_of_range`; pairing of note-ons ignores controllers; two controller forms of one
target at one time keep their form order through the sort; the entries of the four forms of today are unchanged.
**Implementation:** plan §3.7. `src/host/transitions.ts` does not change. `CAPABILITY_REASON` goes. **Gate:** ORCH.

### T017: Adapter

**Files:** `src/host/adapter.ts`, `tests/unit/host-adapter.test.ts`. **Needs:** T005. **Proves:** SC-007 (older host); FR-013, FR-014, FR-015.

**Failing test first**, titles of plan §7.2:
- "an older host": an upload with a controller fails with `unsupported_event_type` and the older-host text, and the fake has recorded no
  request after the refusal, no `param.get` either; `pluginMidi()` is `undefined`; `setProgram` names the older host and sends nothing;
  `panic()` returns an empty list;
- "sets a program while stopped and drops the cached values": `state.capture`, `param.set` with `program / (count - 1)`, `state.capture`; exact 0 and
  1 at the ends; `controller_not_mapped` on a channel without programs; `RangeError` during a run;
- "a program in an upload drops the cached values": a `program` form and a ramp in one upload, then a ramp without `from` sends one `param.get`;
- "panic and stop return the controllers without a ParamID": default as a MIDI number (8192 for a bend); an ID the mapping does not know is
  `{ type: 'unmapped' }`; a `plugin.restart` with `1 << 5` drops the stored mapping.

**Implementation:** plan §3.8, with `olderHostError` of T003. `midi.supported` is the list `host.ready` carried. **Gate:** ORCH.

### T018: Metadata: schema, `snapshotMidi`, generator

**Files:** `contracts/plugin-metadata/**` (snapshot schema, fixtures, contract test), `src/metadata/{midi,generate,snapshot}.ts`,
new `tests/unit/metadata-midi.test.ts`, `tests/unit/{metadata-generate,metadata-command,metadata-schemas,metadata-presentation,metadata-patterns}.test.ts`,
`tests/helpers/metadata-fixtures.ts`, `tests/fixtures/metadata/**`. **Needs:** T005. **Proves:** SC-011 (generator); SC-016 (metadata); FR-041, FR-042.

**Failing test first:**
- `metadata-midi.test.ts`: grouping by type, controller and ParamID; order `pitchBend`, `controlChange` by number, `channelPressure`, then the
  first channel; targets from 1 in that order, one per ParamID; `parameterId` only for a catalog parameter; empty title becomes the type's
  name; the program list, `parameterId` included (S1); no `vstId`, `id` or ParamID anywhere in the serialized member;
- `metadata-generate.test.ts`: the two report lines of plan §3.13 as text, and `none`; two generations byte-identical;
- `metadata-command.test.ts`: a fake host without the `midi` member: exit code not 0, "older than the application", "report what the plugin
  listens to", no snapshot written, an existing one byte-identical;
- contract fixtures: a snapshot without `midi` stays valid; invalid: `count` 1, channel 16, `target` 0, an extra member;
- `metadata-presentation.test.ts:151` and `metadata-patterns.test.ts`: names and counts only; the pattern schema still refuses controllers.

**Implementation:** plan §3.13 (first three bullets) and §4.4. The error is thrown in `dumpSession` before anything is joined or written.
Do **not** touch a committed snapshot under `tests/fixtures/demo-files/` (T040). **Gate:** ORCH.

### T019: Pure module of controller movements

**Files:** `src/validator/controllers.ts`, new `tests/unit/controllers.test.ts`. **Needs:** T005. **Proves:** the calculations of SC-010, and of
SC-009's controller rules; FR-031 to FR-036, FR-038 (as functions).

**Failing test first**, all numbers exact in ms, entries built in the test:
- order: by time, then action, then event; `from`: the last `to` of the target, else the default; a clear empties the memory; a 7-bit and
  a 14-bit controller on one target convert in proportion;
- down is `2 * number > largest`: 63 up, 64 down; 8191 up, 8192 down for a bend on a pedal target; a ramp from or to down is down from its start;
- pedal down 0, note-off 1000, release 2000: up at 3000 gives 5000; never up gives the segment's end; note-off at the moment of the press
  counts as held; press and lift at one time in the middle counts as never lifted, in both file orders;
- C3 (S4 of the spec): (press, lift) at 3000 gives 6000 in a segment of 6000 and 5000 in one of 4000, no `pedal_down_at_end`; (lift,
  press) gives `pedal_down_at_end` at the press and the segment's end;
- two pedal targets: the latest of the times; a pedal on another channel does not hold the note;
- each `ControllerFact`: overlap for both file orders (C2), at the start and strictly inside, not at the end; `ramp_at_clear`; `away_at_clear`, where a
  return at the clear's own time counts only when it stands before it in the file; `past_end`; `away_at_end` never beside `pedal_down_at_end`.

**Implementation:** plan §3.11 (steps 1 to 3) and §3.12, without rule IDs or texts (correction 7). **Gate:** ORCH.

### T020: `MidiIndex`

**Files:** `src/validator/catalog.ts`, `tests/unit/validator-catalog.test.ts`. **Needs:** T005. **Proves:** the lookup of FR-040, FR-043.

**Failing test first:** a snapshot without `midi` gives `known: false`; with it, `controllerAt` finds by type, number and channel and nothing
on another channel; `programsAt`; two entries of one target keep it; `parameterId` is passed on. **Implementation:** plan §3.10, the
interfaces only. `tables()` does not change (T062). **Gate:** ORCH.

### T021: Lane B25, its hidden and timing cases

**Files:** new `EV/lane-b25-build.mjs`, `EV/lane-b25.test.mjs`, `EV/lane-common.mjs`; `host/tests/{pacing_test,profundum_test}.cpp`.
**Needs:** T004. **Proves:** prepares SC-017, SC-019, SC-020. **Lane:** no agent runs it.

**Failing test first**, `lane-b25.test.mjs` (`node --test`): the steps, their order and the exact commands of plan §10.1, among them
`KRATE_DEMO_PROFUNDUM_VST3` with its path in step 4; refusal with exit 2 for uncommitted sources, an install switch that is ON, a busy
machine and a missing bundle; the object directories are four full names and no pattern; judging: one warning, a changed listing or a
missed pacing bar is red.
**Implementation:** plan §10.1, with the helpers of Phases 11, 12 and 16 imported. `KrateDemoHostProfundum_Controllers`
`[.][krate-demo-host-profundum]` by SC-017 (mapping JSON; samples; `param.get` 0.5, 0, 0, 0; the three RMS windows with the file's constants).
`KrateDemoHost_RealtimePacingWithControllers` `[krate-demo][host][performance]`: `pacingRun` gets the optional hook, 11250 pitch bends alternating
between two values away from the centre (PD14), the bars of `:51-54` unchanged. Both compile in the gate and are **not run**.
**Gate:** NATIVE compiles them; own check: `node --check` and `node --test`, quoted. Return done with "deferred to the main loop at close: run
`node specs/krate-demo-phase25/evidence/lane-b25-build.mjs`".

### T022: `snapshot-diff.mjs`

**Files:** new `EV/snapshot-diff.mjs`, `EV/snapshot-diff.test.mjs`. **Needs:** T001. **Proves:** the instrument of FR-052.

**Failing test first:** every differing JSON path is printed once, as a JSON pointer, sorted; added, removed and changed members; array items by
index; exit 0 when all lie under `/midi` or `/build`, 1 with one outside (named as such), 2 for wrong arguments or unreadable JSON.
**Implementation:** plan §8.5, "The record of the snapshots". No dependency. **Gate:** none; quote `node --test`.

### T023: Lane W25 script

**Files:** new `EV/lane-w25.mjs`, `EV/lane-w25.test.mjs`. **Needs:** T001. **Proves:** prepares SC-018. **Lane:** no agent runs it.

**Failing test first:** refusal with exit 2 without a passed B25 record for this HEAD and the same binaries, or without a demo file; the
commands of the two window cases, with `KRATE_DEMO_PRESENTATION_EDITOR=1`; the project folder is new and below `F:/tmp/krate-demo-phase25/`;
the abort is triggered by `action_started` of the action at 2000 ms; judging of planted records: run 1 red with a failed action, a missing kind or
one `return_controller` line; run 2 red with a step not `ok`, another detail than `released 0 notes and 2 controllers`, or another number than two
`return_controller` lines; a leftover host process is red.
**Implementation:** plan §10.2. The lane's shared helpers are imported straight from the scripts of Phases 11, 12 and 16, not from T021's
`lane-common.mjs`, which is written at the same time. **Gate:** none; quote `node --check` and `node --test`. Return done with "deferred to
the main loop at close: run `node specs/krate-demo-phase25/evidence/lane-w25.mjs`".

---

## G4: The host returns what controllers moved (sequential)

### T030: Tracker, return, replies

**Files:** `host/src/controller_tracker.h`, `host/src/process_loop.cpp`, `host/tests/{midi_return_test,midi_delivery_test,run_table_test}.cpp`.
**Needs:** G3. **Proves:** SC-005, the rest of SC-001 and SC-024; FR-009, FR-010, FR-007 (return lines).

**Failing test first** (build and see each red by an assertion):
- `KrateDemoHost_ReturnsControllersOnEveryEnd` by the row of plan §7.1: the three ends as sections; the `tailBlocks` 0 case with its four
  ordered steps and exactly two points; `param.get` right after the reply; exactly one `return_controller` line per moved parameter with ID,
  exact default and the block start of the note-offs; none for a controller the schedule returned; the stop after a panic adds none;
- `DeliversControllers`, "one sample, one target": the panic after it returns the parameter only when 12288 came last;
- `RunKeepsItsParameterIndices`: both controllers are away before the new list arrives; the panic lists each once with its own default and
  the double gets one point for each; a second section: `canTrack` with index -1, index = count and an index of another ID is false.

**Implementation:** plan §3.4 and §3.5 from the tracker call in `applyEntry` to "The replies wait for the edit controller". `canTrack` is asked
before the point is added. The `End` report is pushed after `process()` and `handHeldParamsToMirror`. With panic and stop in one block, the
panic takes all. `stopReleased` stays as it is; `stopReturned` is sized in `beginStart` (PD20). Remove `PLACEHOLDER(T030)`.
**Gate:** NATIVE.

### T031: The allocation case, the compile database

**Files:** `host/tests/alloc_test.cpp`; `build/windows-ninja` configured again (not in Git). **Needs:** T030. **Proves:** SC-006; prepares SC-019.

**Failing test first:** `KrateDemoHost_AudioThreadAllocatesNothing` extended by the row of plan §7.1. Run 1: the schedule and the panic. Run 2:
every mapped controller away and 64 notes on 4 channels, with a `REQUIRE` that this is more than the double has parameters; no panic;
`releasedNotes` has 64 entries and `returnedControllers` each moved parameter once with its exact default. The counter is 0 after each. Prove
that the case can fail: a temporary `push_back` in `returnControllers` makes it red; take it out again and say so in the notes.
**Then** the two commands of plan §8.2 (configure `windows-ninja`, `tidy-vacuity-check.mjs`), and a search that finds the seven new `.cpp`
files of correction 2 in `compile_commands.json`. **Gate:** NATIVE.

---

## G5: Snapshots and the unchanged reports (sequential)

### T040: HOST-REAL metadata, the committed snapshots, the pinned texts

**Files:** `tests/host-real/metadata-fixture.test.ts`; `tests/fixtures/demo-files/fixture-reference/plugin-metadata.json`,
`tests/fixtures/demo-files/profundum/{plugin-metadata-presentation.json,README.md}`, `tests/fixtures/demo-files/seraphis/{plugin-metadata.json,README.md}`,
`tests/fixtures/demo-files/example/plugin-metadata.json`;
the pinned report texts; `authoring/FORMAT.md` (the two hash values of correction 8); `src/metadata/diff.ts` and `tests/unit/metadata-diff.test.ts` (correction 12); new
`EV/records/snapshots.md`. **Needs:** G4. **Proves:** SC-011 on the real fixture; FR-041, FR-052.

**Failing test first:** `metadata-fixture.test.ts`: the generated `midi` member equals the committed one and holds the fixture's table; the two
report lines as text; no ParamID in the member; the count of 2 at `:183` stays (the new parameters are hidden).

**Work:**
1. The binaries are those of the last gate; record their SHA-256. The Profundum and Seraphis modules have the SHA-256 of T001. A difference: STOP (R9).
2. Run `metadata-fixture.test.ts` alone by plan §8.4. Red only because the committed member is missing.
3. Generate the fixture's, Profundum's and Seraphis's snapshots with `runWithProfile`, seeds unchanged (Seraphis: the seed, sidecar and options of
   `tests/host-real/metadata-seraphis.test.ts`, which then passes when it is run alone with `KRATE_DEMO_SERAPHIS_VST3`; the lane script
   `lane-m18.mjs` is not run). The Seraphis README states the new hash, the commit of the phase base and the command that was used. `profundum/plugin-metadata.json` **does not change**
   (FR-052): its hash is pinned, and it is the snapshot made before this phase.
4. `node EV/snapshot-diff.mjs <old copy> <new>` for each. **Profundum and Seraphis must exit 0; otherwise STOP and record the paths** (R8), never edit the
   file by hand. For the fixture each path outside `/midi` and `/build` is explained by plan §3.15.
5. Write the member of `example/plugin-metadata.json` by hand as plan §4.4 says. The README's SHA-256; the two values in `FORMAT.md`;
   `npm run pin:reports`. The diff of an existing pinned text may show the snapshot's hash and nothing else; check each and say so.
6. Run step 2 again: green. Write `snapshots.md` in the form plan §8.5 names.

**Gate:** ORCH. A defect found in C++ is fixed here with a test of its own; then the gate is NATIVE too.

### T041: The reports are the same as before

**Files:** new `tests/unit/reports-before.test.ts`. **Needs:** T001, T040. **Proves:** SC-008; R7.

**Failing test first:** two cases by plan §7.3. Case 1: each demo file of `index.json` has the SHA-256 it had, and its report against the
**stored** snapshot is byte-equal to the stored one. Case 2: against the **committed** snapshots, equal after removing `snapshot.sha256` and
`pluginBuild.bundleSha256` from both sides. The list of files comes from `index.json`, never from the folders. A third small case: a
planted change of one report byte in a temporary copy is found. Prove the red with that planted copy.
**Implementation:** the test only. A difference is a defect of the code that caused it. This test stays in the gate from here on, so G6 to G9
prove SC-008 again. **Gate:** ORCH.

---

## G6: The six actions enter the format (sequential)

### T050: Demo-file schema, action kinds, registry, host profile, FORMAT.md mirror

**Files:** `contracts/demo-file/**`; `src/validator/{types,rules,host-profile,semantic-midi,timeline}.ts`; `src/engine/compile.ts` (`midiOf` only);
`authoring/FORMAT.md`; `tests/unit/{format-doc,validator-registry,host-profile,validator-schemas,validator-midi,validator-profundum}.test.ts`; the
four moved files of correction 10. **Needs:** T041. **Proves:** SC-016 (demo file); SC-012 (tables and worked examples); FR-016, FR-018, FR-019, FR-040.

**Failing test first:**
- contract fixtures: each of the six actions valid; invalid: `controller` missing, `rampDurationMs` as text, an extra member, `note` on a
  `pitch_bend`; a file of today stays valid;
- `validator-registry.test.ts`: 60 rules with the new list (51 errors, 7 warnings, 2 review), severities and check numbers of plan §3.12;
  28 action kinds; `host-profile.test.ts` reads the second branch of the `oneOf`;
- `validator-midi.test.ts` and `validator-profundum.test.ts`: a `controlChange` and a `pitchBend` event are no longer refused for their type;
- `format-doc.test.ts`: the new case "SC-012 the six MIDI actions each have a worked example with 0 findings" by plan §7.1; the field,
  timing and rules tables are compared as today.

**Implementation:**
- the schema by plan §4.1; `midiEvent` is not touched. `MidiAction`, `ACTION_KINDS` (28), `HOST_PROFILE.midi` (six kinds, empty list);
- `rules.ts`: one rule out, three in, new `trigger` texts for the extended rules, the head comment's counts. Texts name no plugin and no source file;
- `semantic-midi.ts`: only the type refusal goes (`:70-73`). The rest is T060;
- `midiOf`: the six cases, final and no stubs. `ramp.from` comes from the resolved movement with the same path; a missing one is an internal error
  with the path. `timeline.ts` only what the grown union needs to compile;
- the four files of `rules/midi_type_not_supported/` move into `rules/midi_control_unavailable/` (correction 10);
- `FORMAT.md`: the six row groups in "Field reference" with the `play_events` rows, a heading and worked example for each action after "midi
  play_pattern", the timing table, the rules table, "MIDI scheduling" (`:1299`). Each example uses the invented plugin, moves the
  controller and returns it, keeps `settleMs` on both sides of a `program_change`, and has 0 findings now and after G7.

**Gate:** ORCH with the expected reds of G6. `npm run typecheck` and `reports-before.test.ts` are green.

---

## G7: Rules, catalog, engine records [P]

Group gate: ORCH with the expected reds of G7.

### T060: Ranges and availability

**Files:** `src/validator/{semantic-midi,semantic-segments}.ts`; `tests/unit/{validator-midi,validator-segments}.test.ts`;
`tests/fixtures/demo-files/rules/midi_control_unavailable/{accept,reject,expect}.json`. **Needs:** T050. **Proves:** SC-009 (its rows);
FR-018, FR-030, FR-053, FR-058, FR-059.

**Failing test first:** one table of numbers one step outside, for each action and event; `rampDurationMs` at both limits and one step
outside; `midi_control_unavailable` once per action or event, for the four causes of plan §3.9 in their order, with message and `allowed`;
on a channel without programs only this rule and no range; a `play_events` with one unavailable event names that event's path; the rule folder in
the form of its neighbours, where `reject.json` gives exactly this rule.
**Implementation:** plan §3.9. `reject.txt` is written by T072. **Gate:** ORCH.

### T061: Resolver and timeline rules

**Files:** `src/validator/timeline.ts`; `tests/unit/{timeline,validator-timeline-rules,narration-hold-points}.test.ts`; new
`tests/fixtures/demo-files/rules/{pedal_not_released,controller_not_returned}/{accept,reject,expect}.json`.
**Needs:** T019, T020, T050. **Proves:** SC-010, SC-009 (timeline rules); FR-017, FR-031 to FR-039.

**Failing test first:**
- `timeline.test.ts` "SC-010 …": every bullet of the spec row with S4, through `resolveSegment`, with one and with two pedal targets; `holdable`
  during a controller ramp, after a `program_change` and with a controller at rest away from its default;
- "FR-037 a program parameter in the catalog is known after a program_change" by plan §7.2 (5/7);
- `validator-timeline-rules.test.ts`: each row of plan §3.12's rule table with the condition met and missed by one step; the three spellings of the
  pedal (`sustain_pedal`, `control_change` 64, an event) give the same result; `contradictory_parameter` in both file orders; `settle_too_short` at 299 and 300 ms
  on both sides; the texts of findings without a controller are unchanged;
- `narration-hold-points.test.ts`: no hold point inside a controller ramp or the settling after a program.

**Implementation:** plan §3.11 and §3.12: the walk collects movements and clears, `controllers.ts` calculates, this file maps facts to
findings with their own `fixHint` (PD12). `settle_too_short` is written here, because it reads sets, sweeps and movements. A movement without
an entry, or with a `parameterId`, is left out. **Gate:** ORCH; `reports-before.test.ts` stays green.

### T062: Tables, catalog, completeness

**Files:** `contracts/catalog/**`; `src/validator/tables.ts`; `src/authoring/{catalog,complete,examples}.ts`; `authoring/AUTHORING.md` (the table of
"Reading catalog.json"); `tests/unit/{validator-tables,authoring-catalog,catalog-complete,authoring-examples,authoring-doc,pack-schema}.test.ts`.
**Needs:** T020, T050. **Proves:** SC-011 (catalog), SC-016 (catalog); FR-042 to FR-044.

**Failing test first:** the rows of plan §7.1 (011) and §7.4 for these files: 28 kinds, 15 supported in the invented plugin's catalog, 60 rules;
the two snapshots with a `parameterId` for programs and for controller 64; `midiEventTypes` equals `playEventTypes(HOST_PROFILE)`, whose list comes
from the demo-file schema; one planted difference per case, a missing list on one side included; no ParamID in the catalog;
`fittingExamples` leaves out the six actions without `midiControllers`, for a catalog with and without elements; a catalog of today stays valid.
In `authoring-examples.test.ts` only the `fittingExamples` cases change; its `NAMES` are T074's.
**Implementation:** plan §3.10 (`tables()`), §3.13 and §4.4. `example-catalog.json` is written again from the builder. **Gate:** ORCH.

### T063: Execution log and cleanup

**Files:** `contracts/execution/**`; `src/engine/{segment,cleanup}.ts`; `tests/unit/{engine-log-view,engine-cleanup}.test.ts`.
**Needs:** T050. **Proves:** SC-014 (log, cleanup), SC-016 (log); FR-048, FR-049.

**Failing test first:** contract fixtures for the four new types (plan §4.5), invalid: `controller` on a `pitchBend`, no `program` on a `programChange`, a
ParamID; the cleanup table of the spec row as `it.each` over four rows with the fake's request list and the detail
`released <n> notes and <m> controllers`; "SC-014 every committed execution log still validates": the three folders, at least 24, 6 and 8 files,
and at least one note entry in each phase.
**Implementation:** plan §3.14 (last two bullets) and §4.5. Steps, order and failure handling of the cleanup stay. **Gate:** ORCH.

### T064: Start values

**Files:** `src/engine/start-values.ts`; `tests/unit/engine-start-values.test.ts`. **Needs:** T017, T050. **Proves:** SC-014 (start values); FR-047.

**Failing test first:** for [set Gain, `program_change`, set Gain] the fake engine host's calls are in file order, and through the real adapter on the
fake client the requests are `param.set`, `state.capture`, `param.set`, `state.capture`, `param.set`, `state.capture`; a file without a program sends
the requests of today; a program after the span's opening transition is no step of that span; a ramp after a program reads its start value.
**Implementation:** plan §3.14, third bullet. **Gate:** ORCH.

### T065: Quality rules

**Files:** `src/validator/quality.ts`; `tests/unit/validator-quality-rules.test.ts`. **Needs:** T050. **Proves:** SC-009 (its row); FR-036.

**Failing test first:** `too_many_simultaneous_changes` counts movements and transitions together, keyed by parameter ID or
`controller target <n>`; two controllers of one target count once; at the limit no finding, one more gives it; without a movement the message is the
one of today; `change_not_heard` and `feature_not_demonstrated` do not look at controllers.
**Implementation:** plan §3.12, the paragraph after the table. The resolved `controllers` come from T061; until its file is there, your cases with a
movement stay red locally, and the gate decides. **Gate:** ORCH.

---

## G8: Engine forms, documents, examples [P]

Group gate: ORCH, no expected red.

### T070: Compile, pieces, holds

**Files:** `src/engine/{compile,pieces,apply-holds}.ts`; `tests/unit/{compile,engine-pieces,engine-apply-holds,engine-segment-holds}.test.ts`.
**Needs:** T016, T061. **Proves:** SC-014 (entries, pieces, holds); FR-047, FR-050.

**Failing test first:** the compiled entries of each of the six actions against the resolver's times, `ramp.from` taken from the resolver; a second
ramp starts where the first ended; `dry.controllers` holds the controller entries and `dry.notes` the notes only; a controller before and one after a
live action lie in two pieces; one hold moves the later movements and their ramps, and none before it; `audibleIntervals` of a segment with controllers
only is empty and of one with notes as today.
**Implementation:** plan §3.14 (first two bullets) and the last sentence of §3.11. **Gate:** ORCH.

### T071: The prose of FORMAT.md and AUTHORING.md

**Files:** `authoring/{FORMAT,AUTHORING}.md`; `tests/unit/{format-doc,authoring-doc}.test.ts`. **Needs:** T050, T061, T062.
**Proves:** SC-023, the rest of SC-012; FR-046.

**Failing test first:** `format-doc.test.ts` "SC-023 …": the table of (heading or paragraph, phrase) of plan §7.1 (023), every statement FR-046 lists;
the second check for both documents: every backticked snake-case name is a rule ID, an action, type or timing class, or in a short list in
the test. A planted `midi_type_not_supported` is found.
**Implementation:** "Same time", "Sounding" (with S5), "Known start values", "Ramp overlap", "Waits and settling", a new section "Controllers"
(what a target is; every segment starts with all controllers at their defaults; a preset may reset them, so all are at default and the pedal is up at a
`load_preset` and a `program_change`; the host returns them at the end of a run). `AUTHORING.md`: how to read the two new lists, and to return every
controller. When a new timeline subsection is needed, the pinned list `TIMELINE_SUBSECTIONS` grows by it. No plugin name, no source file, no
section sign. **Gate:** ORCH.

### T072: Pinned report texts

**Files:** the `reject.txt` files below `tests/fixtures/demo-files/rules/` and the other texts `npm run pin:reports` writes; no test changes.
**Needs:** T060, T061, T065. **Proves:** SC-009 (texts); the pin of the three new rules.

**Failing test first:** `report-text.test.ts` is red for the three new rules. **Work:** `npm run pin:reports`, then read the diff: three new texts
(the moved `reject.txt` holds the new rule's text) and no change in any other. A changed old text is a defect: report it, do not keep it.
Read the three texts as a reader who knows only `FORMAT.md`; a text that does not say what to do is reported with a proposal.
**Gate:** ORCH.

### T073: Profundum examples

**Files:** new `authoring/examples/profundum/action-midi-{pitch_bend,mod_wheel,sustain_pedal,aftertouch,control_change}.json`;
`tests/unit/{authoring-examples-profundum,authoring-pack-profundum,authoring-pack-seraphis}.test.ts`. **Needs:** T040, G7. **Proves:** SC-013; FR-045.

**Failing test first:** plan §7.4's rows for the two tests: the third list of five names, validated against the presentation snapshot; the old
snapshot keeps its 9 supported kinds and 10 files; 26 files in the new pack; a planted `program_change` file is refused.
In `authoring-pack-seraphis.test.ts` the 23 Seraphis files stay; they are Profundum's 26 without the five MIDI names, plus `expand` and `collapse`,
and a new case says that the Seraphis catalog supports none of the six actions and lists no controller and no program.
**Implementation:** each file holds a note, the movement, its return and a segment long enough, 0 errors, 0 warnings, 0 review items (plan
§3.13). `control_change` uses controller 1. **Gate:** ORCH.

### T074: The two test trees

**Files:** new `tests/fixtures/authoring/examples/{example_synth,fixture}/action-midi-{pitch_bend,mod_wheel,sustain_pedal,aftertouch,control_change,program_change}.json`;
`tests/unit/{authoring-fixtures,authoring-presentation,authoring-examples,authoring-pack}.test.ts`. **Needs:** T040, G7. **Proves:** SC-011 and
SC-013 (the test trees); FR-045.

**Failing test first:** the name pins of plan §7.4: sixteen names; 28 supported kinds and 16 files without a schema in
`authoring-presentation.test.ts`; the pack of the fixture's snapshot holds `examples/action-midi-program_change.json`; each file 0 / 0 / 0.
`export-pack-cli.test.ts` and `workflow-chain.test.ts` turn green without an edit.
**Implementation:** plan §3.13. The fixture's files use `pluginId` `fixture` and channels 0 to 14; `program_change` keeps `settleMs` on both
sides. **Gate:** ORCH.

### T075: The real-host file

**Files:** new `tests/host-real/host-midi.test.ts`. **Needs:** T017, T064, T063. **Proves:** SC-015 (run by T080 and CI).

**Test:** the three titles of the spec, word for word, and every sentence of their bullets as an assertion. Case 1 also runs the start-value
pass over [set Gain, program, set Gain] and reads the last Gain from the captured component state. Case 2 reads the four parameters **before**
any stop or reset. The demo file of case 1 is built in the test and passes the validator first. Environment by `tests/host-real/real-host-env.ts`;
after each case no host process of its session is left. No editor, no capture, no window.
You do not run it (T070 is written at the same time): typecheck and lint only. Say so in the notes. **Gate:** ORCH (typecheck, lint).

### T076: The two demo files of lane W25

**Files:** new `EV/w25-five-actions.json`, `EV/w25-abort.json`, `tests/unit/lane-projects-phase25.test.ts`. **Needs:** T040, G7.
**Proves:** SC-018 (beforehand).

**Failing test first**, after `lane-projects-phase12.test.ts`: both files have 0 errors and 0 warnings against `plugin-metadata-presentation.json`; the
first uses each of the five supported actions and returns every controller; the second has pedal and wheel at 1000 ms, a note-off at 1500 ms, a
`set_parameter` at 2000 ms and both returns at 6000 ms; the action whose start is the abort signal is the one at 2000 ms.
**Implementation:** the two files by plan §10.2. **Gate:** ORCH.

---

## G9: Integration (sequential)

### T080: The opt-in host files

**Files:** new `EV/records/host-real.log`; a fix, with a test of its own, where a defect is found. **Needs:** G8. **Proves:** SC-015, SC-011 (real
part); FR-014, FR-015, FR-047, FR-049.

Create one new empty `<msg>` folder below the OS temp directory. Run the NATIVE gate command with `KRATE_DEMO_HOST_MESSAGE_DIR=<msg>`, then the command
block of plan §8.4 with the same `<msg>`: `host-midi`, `metadata-fixture`, `host-real`, `host-gate-messages`, `-t '^(?!.*spec B-13)'`. vitest must report
**exactly 1 skipped** case and no failed one. Keep the whole output as `host-real.log`, with the SHA-256 of host and fixture at its head. Then
delete `<msg>` by its full name. A run over 270 s goes to the background with its log. When a fix changes a file, run the gate lanes of that
file and this run once more. **Gate:** the group's.

### T081: CI steps

**Files:** `.github/workflows/demo-ci.yml`. **Needs:** T080. **Proves:** prepares SC-021; FR-056.

**Check first (red):** a search finds neither step. **Work:** the two steps of plan §8.3, verbatim: "host controller cases" right after "Run native
tests", "host midi" right after "host real". Nothing else changes. **Check after:** the YAML parses; every `run` block passes `bash -n`; the case list
command, run on `build/krate-demo-probes/bin/Release/krate_demo_host_tests.exe`, finds all eight names; `node tools/lint-serial-test-runs.js`,
`node tools/lint-test-scope.js`, `node tools/lint-tidy-scope.js`, and every generated-artifacts check of the `ci.yml` lint job, each quoted by its last line.
Written, **not pushed**. **Gate:** TOOLING.

### T082: `lanes.md` and PENDING-CI

**Files:** new `EV/lanes.md`. **Needs:** T021, T023, T081. **Proves:** the hand-over of SC-017 to SC-021.

One table per lane in the form of `specs/krate-demo-phase16/evidence/lanes.md`: SC IDs, why no agent runs it, what the user does first, exact
command, what it runs, record file, pass line, what a red means, status "open".
- **B25:** `node specs/krate-demo-phase25/evidence/lane-b25-build.mjs`; the main loop commits first and runs nothing else; the user does nothing;
  record `EV/records/lane-b25/`; SC-017, SC-019 (build part), SC-020.
- **W25:** `node specs/krate-demo-phase25/evidence/lane-w25.mjs`; the user unlocks the desktop, turns notifications off and leaves mouse and keyboard
  alone until the last line; record `EV/records/lane-w25/`; SC-018.
- **CI:** the user opens the one roadmap pull request; the main loop copies the job lines into `compliance.md`; SC-021.
- **Order:** B25, W25, CI. B25 is valid until `host/`, `fixture-plugin/` or the Profundum bundle changes.
- **Not needed, and why:** pluginval, screenshots, plugin lints, CPU lane, voice files, authoring trial (no product plugin and no narration
  changes).
- **PENDING-CI:** SC-021 on `orchestrator-windows` and `native-windows` (`demo-ci.yml`), `build-windows` and `test-windows` (`ci.yml`). Proven locally and only
  repeated there: SC-001 to SC-006, SC-024, SC-011 (real part), SC-015.

**Gate:** none; `node --check` on both scripts and both `.test.mjs` files, quoted.

### T083: Closing checks

**Files:** new `EV/records/static-checks.log`, `EV/records/closing.md`; remove `src/placeholder.ts` (created by T005) when nothing imports it.
**Needs:** T082. **Proves:** SC-019 (static part); FR-054; SC-008 and SC-016 at the end.

1. No `PLACEHOLDER(T0` in `host/` or `fixture-plugin/`, no `notImplemented(` in `src/`.
2. Fence: `git status --short` lists only paths of rule 1; `git diff --stat <phase base> -- plugins dsp cmake extern tools .claude` is empty, and so
   is the one for `apps/krate-demo/package.json`, the lockfiles, the tsconfigs and `host-protocol.lock.json`.
3. `midi_type_not_supported` stands nowhere under `apps/krate-demo` but in the tests that prove its absence; `vstId` in no `midi` member and no catalog.
4. ORCH once in full, `node --test` of all scripts under `EV/`, the host source rules, the fixture isolation check.
5. `node tools/lint-odr.js`, `lint-serial-test-runs.js`, `lint-test-scope.js`, `lint-tidy-scope.js`. The three plugin lints are not run: no plugin changed.
6. The compile database is current (T031's search again), then
   `./tools/run-clang-tidy.ps1 -Target krate-demo -BuildDir build/windows-ninja -Jobs 4` with 0 warnings and **no line "Skipping (not in
   compile_commands.json" for a file under `apps/krate-demo/`**. A run over 270 s goes to the background with its log.
7. `static-checks.log` holds the last lines of clang-tidy, typecheck, lint, no-AI, plugin names and the host source rules. `closing.md` holds the
   rest, and for each SC the case or file that proves it, as input for the comply step.

**Gate:** the closing gate of the workflow: ORCH, NATIVE, TOOLING, `lint-odr`, clang-tidy.

---

## Notes for the comply step

- Expected states after the build stage: SC-017, SC-019 (build part) and SC-020 wait for B25, SC-018 for W25, SC-021 for CI. All others are proven in the
  build stage.
- `KrateDemoHost_RunKeepsItsParameterIndices`, `DeliversControllers` and the files of correction 2 are read as they are after T030.
- SC-022 is one line in the roadmap: quote it. FR-052 is `EV/records/snapshots.md`, whose lists are the output of `snapshot-diff.mjs`.
- Two readings can still be overruled by the user (plan §13): the reading of Q15 (FR-057, FR-058), and DS8's error and warning.

---

## Defects found

- **G6 gate, fixed: `schema-findings.test.ts`.** The case pinned the closed list of four `midi` actions. FR-016 makes it ten, so the
  six names were added after `play_pattern` and the title says "ten" (correction 9, last paragraph). No other assertion changed.
- **G6 gate, expected red until a later group: `authoring-pack-refusals.test.ts` and `narration-pronunciation.test.ts`.** The table
  "Expected reds, by gate" leaves both files out, but they build a pack as the listed `authoring-pack.test.ts` does. Only these four
  cases are meant:

  | Case | Green from |
  |---|---|
  | `authoring-pack-refusals`: "FR-022 buildPack refuses E_CATALOG_INCOMPLETE when checkCatalogComplete returns one difference" | G7 (T062) |
  | `authoring-pack-refusals`: "exportPack leaves no pack directory and no staging directory on either refusal (E_CATALOG_INCOMPLETE)" | G7 (T062) |
  | `narration-pronunciation`: "same entries, one order, four outputs" | G7 (T062) |
  | `authoring-pack-refusals`: "with the real modules buildPack calls each exactly once" | G8 (T074) |

  Cause at G6: `HOST_PROFILE.midi` has six kinds since T050 and `buildCatalog` still copies it, so `catalog.schema.json` refuses
  `channelPressure` and `programChange` (`E_CATALOG_INVALID`). **T062 must not add the two values to that enum:** FR-044 keeps the
  schema's four values and derives the list with `playEventTypes`. Checked with a temporary patch, since taken out: with the derived
  list the two refusal cases pass; with a `supported` rule for the six actions in `tables()` as well (plan §3.10), the pronunciation
  case passes too. The last case then stops at `E_EXAMPLE_COVERAGE`, which names exactly the six `action-midi-*.json` files of T074.
- **G8 gate, fixed: `workflow-chain.test.ts`.** T074 says it turns green without an edit. It did not: the fake host that
  `tests/helpers/workflow-chain.ts` gives to `metadata` had no `midi` option, so the chain's snapshot listed no controllers and
  `export-pack` refused the six new examples of the fixture tree. The helper now reports the fixture plugin's mapping (FR-051). No
  assertion changed.
- **G9 gate, fixed: 8 clang-tidy warnings** in `host/src/{midi_mapping,schedule}.cpp` and `host/tests/{profundum,run_table}_test.cpp`. No
  suppression, no changed assertion. The table is in `EV/records/closing.md`.
- **G9 gate, wording of T083 step 6 and plan §8.2: one "Skipping" line is allowed.** It names
  `apps/krate-demo/fixture-plugin/src/fixture_probe_popups.cpp`. Phase 3 (PD15) decided that this probe file is the one allowed skip and that
  `VSTWORK_BUILD_KRATE_DEMO_PROBES` stays OFF in `build/windows-ninja`; `tidy-vacuity-check.mjs:19` and Phase 9 follow that. The spec asks for the
  changed files only (FR-054, SC-019), and this file is unchanged. A "Skipping" line for any other file under `apps/krate-demo/` is still red.
