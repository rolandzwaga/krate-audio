# Tasks: Krate Demo Phase 12, Demo Host Presentation Integration

**Spec:** `specs/krate-demo-phase12/spec.md` (DS1 to DS13, FR-001 to FR-070, SC-001 to SC-036, Clarifications of
2026-12-25). **Plan:** `specs/krate-demo-phase12/plan.md` (§0 corrections, §2 architecture, §3 module design 3.1 to 3.16,
§4 contracts 4.1 to 4.5, §5 dependencies, §6 safety, §7 test plan, §8 build integration, §9 plugin side, §10 lanes,
§11 risks R1 to R14, §12 PD1 to PD23).
**Contract:** `specs/krate-demo/contracts/presentation-api.md` 1.0, frozen: called, never changed.
**Roadmap:** `specs/Krate-demo-roadmap.md` Phase 12; Decisions log (S1 no AI inside, S4 validation is the only gate).
**Date:** 2026-12-25. **Branch:** `feat/krate-demo`. HEAD at writing: `c414cc3b4`.
**Status:** DRAFT task list. Nothing implemented. **Platform:** Windows only (user ruling 2026-12-15).

**THE APPLICATION CONTAINS NO AI.** No task adds a model call, a speech service, an MCP server or a network call.

---

## How to read this file

- Groups run in order. A group marked **[P]** runs its tasks at the same time. Each of its tasks creates new files, or
  edits existing non-barrel files that no other task of the group touches (the rule of Phases 10 and 14). The file lists
  are pairwise disjoint within each group.
- Barrels, both kinds of source list and every other shared line are written by G2. After G2 no task edits a
  `CMakeLists.txt`, an `index.ts` barrel, `package.json`, a tsconfig or a lint config. One file named `index.ts` is a
  module and no barrel: `src/presentation/index.ts` (T017).
- Each task is the executor's binding instruction: files, the failing test to write first, the implementation, the gate.
  Where `plan.md` holds a signature block, a table, a JSON shape or a PD, the task names it and **that plan text binds
  the task as if copied here**, as amended by the corrections below. The same holds for the bullets of an SC that the
  task proves: every bullet becomes an assertion. A task never changes an FR or an SC.
- **Canonical order: failing test, implement, zero warnings, tests pass.** G2 freezes every cross-module signature with a
  compiling placeholder body. TypeScript: `notImplemented('T0xx')`. C++: a comment `PLACEHOLDER(T0xx)` and a neutral
  return value. A task writes its test first and runs it red, by a placeholder, a missing file or an assertion, never by
  a type error in a file it does not own.
- **C++ is test-first across groups.** G3 writes the cases against the frozen headers. They compile and are red at G3's
  gate; G4 turns them green. A red case fails **by an assertion, never by a crash, a hang or a compile error**: every
  loop that waits for a message or an operation has a bound.
- Paths are relative to `apps/krate-demo/` unless they start with `specs/`, `tools/`, `plugins/`, `extern/`, `cmake/` or
  `.github/`.
- **No probe** in this phase. **No new C++ executable**, so no scan root and no clang-tidy script changes: both
  directories are already in `tools/affected-tests.js:49,53`, `tools/tidy-changed-files.js:40`,
  `tools/header-consumers.js:41` and `tools/run-clang-tidy.ps1` (target `krate-demo`). **No `editor.uidesc` change**, so
  no XSLT. A task that finds it needs one: STOP AND SURFACE.
- Never commit, never push, never trigger CI. The main loop commits; the user opens the one roadmap pull request.

### Preconditions the main loop meets before the build stage

1. `spec.md`, `plan.md` and `tasks.md` of this phase are committed. The untracked `macos.txt`,
   `specs/krate-demo-phase14/evidence/records/lane-b14/` and `specs/krate-demo-phase15/` are not this phase's and are
   tolerated.
2. Phase 11's lanes W11 and U11 are **not** needed yet (spec "Lanes", order): they need the user, and they must have passed
   before lane B12. T001 records which of them is open and goes on.
3. The bundle `build/krate-demo-probes/VST3/Release/Profundum.vst3` still has the SHA-256 of the last B11 record. T040
   needs it and builds no Profundum target.
4. No other workflow, build or gate uses this tree while the build stage runs.

### Dispatch instructions (read before converting this file into groups)

- **`native_targets`:** `krate_demo_host`, `KrateDemoFixture`. **`test_targets`:** `krate_demo_host_tests`,
  `krate_demo_fixture_tests`. **`plugins_touched`:** EMPTY. Never a product plugin bundle target.
- **`args.build_tree`:** `dir` = `build/krate-demo-probes`, `configure` =
  `"C:/Program Files/CMake/bin/cmake.exe" -S . -B build/krate-demo-probes -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DSMTG_CXX_STANDARD=20 -DVSTWORK_BUILD_TESTS=ON -DVSTWORK_BUILD_KRATE_DEMO_PROBES=ON -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF -DGIT_EXECUTABLE="C:/Program Files/Git/cmd/git.exe"`.
  No `args.gate_prefix`: no `profundum_tests` in this phase.
- **Parallel groups:** G3, G4, G6, G7 and G9 are `parallel=true`. G1, G2, G5, G8 and G10 are sequential.
- **Gate lanes per group**, chosen from the files: G2, G3, G4: ORCH and NATIVE (G3 also TOOLING). G5: ORCH (NATIVE when
  T040 had to fix C++). G6, G7, G8, G9: ORCH. G10: the closing group: every lane the phase touched, with `lint-odr` and
  clang-tidy. Files under `specs/` are reached by no lane, so T001, T025, T066, T080 and T090 run their own checks and
  quote the last lines.
- **Planned stops** (the task returns **blocked**, having written nothing further): T001 (Phase 11's lane B11, an unexpected
  tree, an unexpected name hit); T040 (the Profundum bundle is not the one of lane B11, plan R11); any task that needs a
  frozen signature changed (rule 7), a path outside rule 1, or a change to an existing test that neither plan §7.4 nor
  correction 2 lists (R10).

### Rules every task obeys (a task that breaks one is defective)

1. **Scope fence.** Only these paths change in the build stage:
   - `contracts/{host-protocol,execution,plugin-metadata,catalog,validation-report,demo-file}/**`;
     `authoring/{FORMAT,AUTHORING}.md`; `authoring/examples/profundum/**`;
   - `host/CMakeLists.txt`, `host/tests/CMakeLists.txt`, `fixture-plugin/tests/CMakeLists.txt` (T004 only);
     `host/src/{presentation_bridge,presentation_methods,protocol,errors,host_methods,plugin_session,plugin_ui_calls,host_app}.{h,cpp}`;
     `host/tests/**`; `fixture-plugin/src/**`; `fixture-plugin/tests/**`;
   - `src/{host,presentation,metadata,validator,authoring,engine,cli}/**`; the temporary `src/placeholder.ts`;
   - `tests/unit/**`, `tests/helpers/**`, `tests/host-real/**`, `tests/fixtures/{demo-files,authoring,metadata}/**`;
   - `probes/checks/{no-input-injection,no-ai-no-network}.mjs` and their `.test.mjs`; `tools/lint-demo-no-ai.js` (T024
     only); `specs/krate-demo-phase12/**`.

   **Never:** `plugins/`, `dsp/`, `cmake/`, `extern/`, root `CMakeLists.txt`, root `tests/`; `contracts/presentation/`;
   `package.json`, any lockfile, any tsconfig, `eslint.config.mjs`, any `vitest*.config.ts`; `.github/`,
   `.claude/`, `tools/hooks/`, any other `tools/` file; `host/src/{process_loop,schedule,mirror,writer_thread}.*`;
   `fixture-plugin/resources/`; `src/{capture,narration,project,assembly}/`; other phases' `specs/` folders; the
   untracked paths of precondition 1 (never read into a task, moved or deleted).
2. **Never the user's real setup.** A plugin is loaded from `build/krate-demo-probes` by explicit path, never from a
   system VST3 folder. No test writes to a system plug-in folder, `ProgramData` or the user's settings. C++ cases with an
   editor use `ScopedSettingsDirRedirect` and `ScopedUserProfile`, as `host/tests/settings_test.cpp:98-128`. Test projects
   live under `useTempDir`. Agent scratch goes to `F:/tmp/krate-demo-phase12/`, gate logs to `F:/tmp/gate/`.
3. **Never a lane that needs the user or the main loop.** No agent builds a plugin bundle, runs pluginval,
   `tools/gen-screenshots.js`, a CPU lane, a recorder, a real editor window, `krate-demo run` against a real host, or a
   lane script (other than `node --check` and its `.test.mjs`). Hidden cases `[.]`, `[performance]` and the "spec B-13"
   case are never run by an agent.
4. **No AI, no network.** No `fetch`, `node:http(s)`, `node:net`, `node:tls`, `node:dgram`, `node:dns` or WebSocket in
   any new file. No new dependency of any kind. No plugin name and no element ID in `src/` or `host/src/`.
5. **Semantic, never positional; no input.** No screen coordinate in a contract, a demo file, the catalog, a message or an
   option. Nothing generates a click, a key or a mouse move. An unvalidated file is never replayed: `compile` takes only
   a `ValidatedDemo` that the gate issued.
6. **Zero warnings.** `npm run typecheck`, `npm run lint`, MSVC, clang-tidy. A suppression needs its reason on the same
   line. No `.skip`, `.only`, `.todo`, `skipIf` or `runIf` in `tests/unit/`. Never a digest over float samples.
7. **Frozen signatures.** After G2 every export of plan §3's signature blocks and of T003's and T004's lists is frozen. A
   task adds private helpers in its own files freely. A needed change to a frozen signature is STOP AND SURFACE, never an
   edit of another task's file.
8. **One heavy job at a time.** A [P] task never builds C++, never runs `npm ci` and never the whole suite (the group's
   gate does). It runs only light commands on its own files: `npx tsc --noEmit -p tsconfig.json`,
   `npx eslint <its files> --max-warnings 0`, `npx vitest run <its test files and the tests that read what it changed>`,
   `node --test <its .mjs>`. An error in a file another task of the group owns is noted, not fixed. A sequential task may
   run one capped build (`-- -m:2 /nr:false`). No tool call over 270 s.
9. **Threads.** Every call into the plugin runs on the host's UI thread. No presentation code waits for, locks against or
   is called from the audio thread, and nothing it does may block that thread.
10. **Version first.** Every reader of a contract file parses JSON, reads the version alone, and refuses a value it does
    not know by name, before Ajv runs. Every schema stays closed, every new member is optional, and each changed schema
    keeps a valid fixture written before Phase 12.
11. **Name check (ODR).** Before adding a class or struct: `grep -rnwE "(class|struct) <Name>" dsp plugins apps/krate-demo tests`;
    before an exported TypeScript name: `grep -rnw "<Name>" src tests`. Only the task's own declaration or a hit that
    T001 accepted.
12. **Byte-stable files.** New text files are UTF-8 without a byte order mark, LF, one final newline.
13. **Never hide a red.** No assertion is weakened, no time limit raised, no workload cut. An existing test changes only as
    plan §7.4 and correction 2 allow, and the task's notes list each changed assertion with its FR.

### Lanes (referenced by every task)

- **ORCH**, from `apps/krate-demo`: `npm ci`, `npm run typecheck`, `npm run lint`, `npx vitest run`,
  `npm run test:contracts`, `npm run check:no-ai`, `npm run check:plugin-names`.
- **NATIVE**: the capped build of `native_targets` and `test_targets` in the build tree, `tools/check-build-warnings.js` on
  its log, then `node tools/run-gate.js --share 4 --bin build/krate-demo-probes/bin/Release` over both test executables
  with the filter of correction 1.
- **TOOLING**: `node --check` and the self-test of a changed `tools/*.js`; `lint-serial-test-runs`, `lint-test-scope`,
  `lint-tidy-scope`.
- **HOST-REAL** (opt-in vitest over the real host and the fixture bundle, no window). No gate runs it; T040 and T090 do,
  with the command block of plan §8.4: the three environment variables, a new empty message directory that the
  `run-gate.js` call right before had in `KRATE_DEMO_HOST_MESSAGE_DIR` too, and `-t '^(?!.*spec B-13)'`. Exactly **1
  skipped** case, else red.
- **Lanes no agent runs:** B12, C12 and CI, registered in `specs/krate-demo-phase12/evidence/lanes.md` by T090.

### Corrections to the plan made in this list (binding; no FR or SC changes, every assertion kept)

1. **Gate filter.** The filter of plan §8.4 is refused: `tools/run-gate.js:90-93` demands all four timing exclusions. Used
   here: `~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]`.
2. **Existing files that change beyond plan §7.4**, each only as stated:

   | File | Change | Task |
   |---|---|---|
   | `tests/unit/capture-region.test.ts` (the lock case, Phase 9 SC-023) | the two expected lists gain the 8 `presentation.*` methods in the order of plan §3.4 and `presentation.events`. The `not.toMatch(/move\|position\|rect/i)` check stays and covers the new names | T002 |
   | `tests/unit/host-fake-spawn.test.ts` | `protocolAjv()` also loads `contracts/presentation/*.schema.json`; a reply with an `error` member is checked against `common#/$defs/error`, except for a method whose own response schema is an error (the rule of `src/host/schemas.ts`, `responseIsError`). Every line stays schema-checked, and the last case also asserts that only the seven `presentation.*` methods answered with such an error | T002 |
   | `tests/unit/cli.test.ts`, `metadata-cli.test.ts` | the command list and the help rows gain `presentation` | T003 |
   | `tests/unit/{interfaces,host-api-types,engine-api-types}.test.ts` | new exports and members in the pinned lists | T003 |
   | `tests/unit/source-scan.test.ts:193` | `ALLOWED_PRESENTATION_CALLS` stays as it is. The scan gains one case: only `src/engine/{presentation,run}.ts` call a member of `HostPresentationApi` (`.performAction(`, `.setState(`, `.getSchema(` and the other five); `segment.ts` only passes the object on | T003 |
   | `contracts/catalog/catalog-contract.test.mjs:35` | the members a catalog may leave out gain the three new ones; the valid and invalid sets grow | T021 |
   | `tests/unit/authoring-doc.test.ts` | the expected rows of "Reading catalog.json" gain the new members | T021 |
   | `presentation-schema-{major2,other-plugin,malformed}.json` in `tests/fixtures/demo-files/example/` | the same new `default` as the base file, because `demo-fixtures.test.ts:145` demands that each differs in one member only | T022 |
   | `fixture_bundle_test.cpp:307`, `fixture_schema_test.cpp:200` | `schemaRevision` 2 | T033 |
   | `tests/unit/{metadata-schemas,validator-schemas,pack-schema,validation-inputs-export}.test.ts` | only a pinned list of schema files or context members | the task that changes the list |
   | engine and metadata tests that assert the exact list of host requests | the list gains `presentation.getCapabilities`, nothing else | T035, T051, T070 |
   | `contracts/execution/execution-contract.test.mjs` | the fixture lists, the pinned required lists, seven cleanup steps | T019 |
   | `tests/unit/presentation-state.test.ts`, `engine-presentation-tracker.test.ts` | FR-026 as corrected on 2026-12-25: a panel or section that cannot collapse has no expansion. The test schema's `lfo.section` offers `expand` and `collapse`; three cases are new; every older assertion stays. Done by the main loop | T061 |
   | `tests/unit/authoring-pack-profundum.test.ts` | the pack of the snapshot without a schema holds today's ten examples (FR-033). Done by the main loop; T081 adds the pack with a schema | T061, T081 |
   | `tests/unit/{engine-failures,engine-pause-abort,engine-run-failures,engine-segment,run-cli-run}.test.ts` | the Proxy around the host adapter reads a property with the adapter itself as `this` (`Reflect.get(target, prop, target)`), because `presentationApi` is a getter over private fields. No assertion changes. Done by the main loop on 2026-12-25 | T051 |
   | `tests/unit/engine-api-types.test.ts` | `presentation.ts` also exports `queryState` (the full query after lost events, FR-008), because `source-scan.test.ts` allows the call only there. Done by the main loop, with the poll loop's resync in `segment.ts` | T072 |
   | `tests/unit/engine-presentation-initial.test.ts` | its failing steps run with `retries: 0`, because FR-050 now gives them a second attempt; the attempt counts are asserted in `engine-presentation-failures.test.ts`. `run.ts` ends the run with the `stop` of a refused revalidation. Done by the main loop | T073 |

   **Any other existing test** that goes red only because it pins a closed list, a count, a set of schema files or a host
   version that an FR of this phase extends may be extended by the task that causes it: entries are added, no assertion is
   removed or loosened, and the task's notes name the file, the lines and the FR. A **test double, fixture or helper** that
   goes red only because it does not know a member this phase adds may be adapted in the same way: every assertion and its
   meaning stay, and the notes name the file and the lines. Any other change to an unlisted test is still a planned stop.

   `page.main` of the example synth and of Profundum stays. Only the **fixture plugin's** `page.main` is replaced.
3. **`METHODS` and the nine new contract files land in one task** (T002): `src/host/schemas.ts` compiles one schema per
   method name, so either half alone breaks every host test. The fake host answers the new methods from that moment.
4. **The host profile flips with the rules** (T050), not with the protocol: `src/validator/semantic-host.ts:117` refuses
   `select_page` until then.
5. **`AUTHORING.md` changes with the catalog schema** (T021), not with the pack code: `authoring-doc.test.ts` compares its
   table with that schema.
6. **Two pure parts get their own files**, so that they can be written at the same time as their users:
   `src/engine/presentation-tracker.ts` (`PresentationTracker`, `expectedState`, `restoreRequests`) and
   `src/validator/presentation-walk.ts` (the walk and the highlight count of plan §3.8, without rule names).
   `src/engine/presentation.ts` re-exports the first, so plan §3.12's names are importable from there.
   `presentationFindings` in `semantic-host.ts` maps the second to findings.
7. **HOST-REAL is no gate lane.** T040 and T090 run it themselves.
8. **`presentation.events` does not enter the execution log's `hostEvents`**: that list is closed to six methods
   (`execution-contract.test.mjs:382`) and plan §4.5 adds none. The tracker consumes the events.
9. **Fixtures of `contracts/capture` and `contracts/execution` with host version 0.2.0 or rung 1 stay as they are.** They
   were written before this phase and must stay valid.
10. **The parser of the `presentation` command** is `src/cli/presentation-args.ts` (T042). `usage.ts` only calls it, so the
    shared file is finished in G2.
11. **`operationId` is a number** in every TypeScript signature and document type, as the frozen contract says
    (`contracts/presentation/common.schema.json`, `$defs.operationId`, an integer). Only the parser of `--operation-id`
    turns text into that integer, and refuses anything else with exit 2. The wait's `params.operationId` refers to the same
    definition.

### Expected reds, by gate (for the gate reporter)

| Gate after | Expected red | Green from |
|---|---|---|
| G2 | none | |
| G3 | any case whose name begins with `KrateDemoHost_Presentation`, and `KrateDemoFixture_PanelExpandCollapse`, `KrateDemoFixture_PanelRefusesOpen`, `KrateDemoFixture_ScrollToRegion`, `KrateDemoFixture_ResetRestoresPanelAndScroll`. Some of the first may already be green. Every other case must be green | G4 |
| G4 to G10 | none | |

Any other red, a crash, a hang, a compile error or a warning is a real red.

---

## Dependency overview

```
G1 (seq)  T001 start record, precondition check, name check
G2 (seq)  T002 host protocol + method names + fake host   T003 orchestrator scaffold   T004 native scaffold
G3 [P]    T010 scripted double      T011 fixture core + headless editor   T012 presentation_test.cpp
          T013 wait cases           T014 audio cases       T015 window cases (hidden)   T016 fixture panel/scroll cases
          T017 host port + rungs    T018 presentation-state                T019 execution contracts + log
          T020 snapshot schema + check   T021 catalog schema + AUTHORING.md   T022 example documents
          T023 fake-presentation    T024 lints and checks  T025 lane B12 + null   T026 example names
G4 [P]    T030 bridge   T031 methods   T032 wiring + source rule   T033 fixture plugin + sidecar
          T034 validator context, report, tables   T035 metadata   T036 tracker   T037 retry verdicts
          T038 presentation walk    T042 CLI
G5 (seq)  T040 HOST-REAL, then the two committed snapshots
G6 [P]    T050 demo-file schema + rules + FORMAT.md + examples (one step)
          T051 run.ts: stage 2 as a function       T052 engine/presentation.ts
G7 [P]    T060 pack   T061 Profundum examples   T062 compile + pieces   T063 no coordinates   T064 no element IDs
          T065 real-editor round trip (opt-in)   T066 lane C12 script
G8 (seq)  T070 initial steps + reset   T071 poll loop   T072 finish   T073 retry + findings   (all edit segment.ts)
G9 [P]    T080 lane projects   T081 Profundum pack end to end
G10 (seq) T090 HOST-REAL, lanes.md, PENDING-CI   T091 closing checks
```

## SC to task map

| SC | Task(s) | SC | Task(s) |
|---|---|---|---|
| 001, 002, 004, 005 | T012; T030, T031, T032, T033 | 021 | T042; C12 |
| 003 | T013; T030, T031; window: T015, C12 | 022 | T024, T063 |
| 006 | T014; T030 to T032; timed: B12 | 023 | T024, T064 |
| 007 | T002 | 024 | T016; T033 |
| 008 | T017 | 025 to 028 | T066, T080, T015; C12 |
| 009 | T020, T035, T040; CI | 029 | T025; B12 |
| 010 | T038, T050, T062 (`pageTabs`) | 030 | T090; CI |
| 011 | T050 | 031 | T051, T070 |
| 012 | T021, T026, T060, T061, T081 | 032, 033, 036 | T036, T072 |
| 013 | T066; C12 | 034 | every gate; T091 |
| 014 | T052, T070 | 035 | T038, T050 |
| 015, 016 | T071 | 017 | T062 (fixture), T071 |
| 018 | T037, T073 | 019 | T036, T052, T070, T065; C12 |
| 020 | T019, T034 | | |

---

## G1: Phase start (sequential)

### T001: Start record, precondition check, name check

**Files:** new `specs/krate-demo-phase12/evidence/records/start.md`. **Needs:** nothing. **Proves:** nothing.

1. `git status --short`: clean but for the paths of precondition 1. Anything else: STOP.
2. Record `## Phase base: <40-hex HEAD>` as a line of its own (read later by `phaseBase()`), the branch, `node --version`,
   the installed Ajv version (8.20.0), and the option lines `KRATE_PRESENTATION_API` (ON),
   `VSTWORK_COPY_TO_VST3_FOLDER` (OFF) and `VSTWORK_INSTALL_PRESETS` (OFF) of `build/krate-demo-probes/CMakeCache.txt`. An
   install switch that is ON: STOP. A missing tree: configure it with the dispatch command.
3. `specs/krate-demo-phase11/evidence/records/lane-b11/result.json` exists with `passed: true`. Else STOP. Note in the
   record whether `lane-w11` and `lane-u11` have passed or are open; an open one is no stop (precondition 2). Record the SHA-256 of the built `Profundum.vst3` module beside
   the one in the B11 record. A difference: STOP (R11).
4. Name check, rule 11, for: `PresentationBridge`, `PresentationMethods`, `TestDoublePresentation`, `HeadlessEditor`,
   `HostPresentationApi`, `PluginAnswer`, `CapabilitiesAnswer`, `WaitAnswer`, `ContractError`, `ContractErrorCode`,
   `SnapshotPresentation`, `PresentationIndex`, `ViewModel`, `ViewStep`, `HighlightModel`, `PresentationTracker`,
   `PresentationIo`, `RetryVerdict`, `presentationProblems`, `blockingActions`, `fittingExamples`, `PresentationOutput`.
   Known and accepted: `HeadlessEditor` in `plugins/disrumpo/tests/`, `plugins/iterum/tests/` and
   `plugins/profundum/tests/`: test-only, other executables, never linked with `krate_demo_host_tests`. Any other hit of a
   class, struct or exported type: STOP.
5. Create `specs/krate-demo-phase12/evidence/records/` (the roots of T024 read `evidence/`).

**Gate:** none. Quote the outputs in the record.

---

## G2: Scaffold (sequential)

### T002: Host protocol contract, method names, fake host

**Files:** `contracts/host-protocol/`: 9 new schemas, `common.schema.json`, `host-capabilities.schema.json`,
`host-ready.schema.json`, `host-protocol.lock.json`, `host-protocol-contract.test.mjs`, `fixtures/**`;
`src/host/{protocol,errors,schemas,types,client}.ts`; new `src/host/presentation-types.ts`; `tests/helpers/fake-host-core.ts`;
`tests/unit/{host-slate,capture-region,host-fake-spawn}.test.ts` (the last two as correction 2 says).
**Needs:** T001. **Proves:** SC-007; FR-009, FR-012, FR-063 (protocol).

**Failing test first**, in `host-protocol-contract.test.mjs`:
- the lock lists exactly 34 methods and 11 notifications; the name lists in `common` and in `host-ready` `$defs.methodName`
  both equal the test's own list;
- the presentation schemas are loaded once per Ajv instance, and every `$ref` of the new files resolves;
- each new schema has at least one valid and one invalid fixture: `params` without `request`, an extra member, `timeoutMs`
  0 and 60001, `events` with 513 entries, `dropped` 0;
- `host.capabilities` and `host.ready` with 26 methods and rung 1 (today's fixtures, unchanged) stay valid; new fixtures
  with 34 methods and rung 2 are valid; rung 3 is refused in both.

**Implementation:** plan §3.4 and §4.2 verbatim. `presentation-events.schema.json` carries the ordering sentence of PD3 in
its `$comment`, and "empty only with `dropped`" as a schema condition. TypeScript names of plan §3.5's last bullet: the 8
methods in the order of §3.4 after today's 26; `presentation.events`; both error names; `CONTRACT_DIRS` gains
`presentation`; `HostCapabilities.presentation.rung` is `1 | 2`; `HostEvent` gains the event. The document types come from
the new `src/host/presentation-types.ts`, which **this task writes in full** (all documents of the eight operations, the
event, `ContractError`, `ContractErrorCode` with the ten codes, `OperationRecord`). In `client.ts` only what the new names
need to compile; the timeout rule is T017.
Fake host: it reports 34 methods and rung 2, and an option gives the old answer (26 methods, rung 1). By default it answers
`presentation.getCapabilities` with `{ supported: false, reason: 'no_interface' }` and the other seven with
`presentation_not_supported`; a hook `onPresentation?(method, params)` replaces that (T023 uses it).
**Gate:** ORCH.

### T003: Orchestrator scaffold

**Files:** new `src/placeholder.ts`, `src/host/presentation-api.ts`, `src/validator/{presentation-state,presentation-walk}.ts`,
`src/metadata/presentation-check.ts`, `src/engine/{presentation,presentation-tracker}.ts`,
`src/cli/{presentation,presentation-args}.ts`; edited `src/host/{index,types,adapter}.ts`,
`src/validator/{index,types,gate}.ts`, `src/metadata/{index,types,errors}.ts`, `src/authoring/{index,catalog,examples}.ts`,
`src/engine/{index,categories,compile,pieces,segment}.ts`, `src/cli/{usage,run,help,validation-inputs}.ts`;
`tests/helpers/engine-run-context.ts`; the T003 rows of correction 2.
**Needs:** T002. **Proves:** nothing alone; prepares FR-014 to FR-057.

**Failing test first:** the pinned lists of `interfaces`, `host-api-types`, `engine-api-types` and `cli` with the new names;
`cli.test.ts`: `krate-demo help` has a `presentation` row and `krate-demo presentation` without arguments exits 2 with its
usage; the new `source-scan` case of correction 2 with a planted copy of each kind.

**Implementation:** every exported signature of plan §3.5 to §3.14, with placeholder bodies, and no behaviour change for a
file that uses nothing new:
- `HostAdapter.presentationApi` (a lazily built `createPresentationApi(…)`); `HostPresentationApi`, `PluginAnswer`,
  `CapabilitiesAnswer`, `WaitAnswer`;
- §3.7: `SnapshotPresentation`, `Snapshot.presentation?`, `presentationProblems`, the error code
  `presentation_schema_invalid`; §3.8: `PresentationIndex`, `ViewModel`, `ViewStep`, `HighlightModel` and their functions;
  `ValidationContext.presentationCapabilities?`; `ValidatedDemo.presentation` (always `undefined` for now);
  `EntryState.pageId?` and `panels?`;
- `presentation-walk.ts`: `walkPresentation(input): readonly WalkProblem[]`. Input: `{ index, tables, segment, entry,
  capabilities, maxHighlights }`; the actions come with their cursor time and index. `WalkProblem` is a union of
  `{ kind: 'element_unavailable', at, need, elementId, wanted }`, `{ kind: 'too_many_highlights', at, showing, max }`,
  `{ kind: 'page_without_tab', at, pageId, pagesWithTab }` and `{ kind: 'highlighting_not_offered', at }`. `at` is an
  action index or `{ entry: 'pageId' }` or `{ entryPanel: k }`. Also `followView(input): readonly ViewModel[]`, the view
  before each action, for T080;
- the catalog's optional `elements`, `highlightStyles`, `maxHighlights` and `fittingExamples` (types and placeholder);
- §3.10: `LiveAction.pageTabs?`, `CompiledSegment.entry.page?` and `panels?`, `CompiledDemo.presentation`, and
  `blockingActions`, which for now returns `seg.liveActions`; `DryRunOutline.liveActions[].type` widened to the three
  live types (`src/engine/index.ts:48`);
- §3.11 to §3.13: `RunContext.revalidate`, all names of `presentation.ts` and `presentation-tracker.ts`,
  `SegmentFailure.contractError?` and `.presentation?`, `RetryVerdict`, `retryVerdictOf`;
- the CLI: `CommandName`, `ParsedCommand` (`sub: 'presentation'`, with the parsed options of §3.14), `USAGE`, the help row,
  the dispatch by dynamic import, and `parseCommand` calling `parsePresentationArgs`; `validation-inputs.ts` passes
  `snapshot.presentation` into both context members (no effect yet: no snapshot has one).

**Gate:** ORCH.

### T004: Native scaffold

**Files:** `host/CMakeLists.txt`, `host/tests/CMakeLists.txt`, `fixture-plugin/tests/CMakeLists.txt`; new
`host/src/presentation_bridge.{h,cpp}`, `host/src/presentation_methods.{h,cpp}`; `host/src/{protocol,errors}.{h,cpp}`;
`host/src/{plugin_session,plugin_ui_calls,host_methods,host_app}.h`; new placeholder TUs
`host/tests/presentation_{test,wait_test,audio_test,window_test}.cpp` and
`fixture-plugin/tests/fixture_panel_scroll_test.cpp`; `host/tests/{test_double_plugin,host_test_support}.h` with
placeholder bodies in their `.cpp`; `host/tests/{protocol_test,slate_drawn_test}.cpp`; `fixture-plugin/src/fixture_view_host.h`.
**Needs:** T002. **Proves:** FR-009 (table), FR-012 (host side).

**Failing test first:** `protocol_test.cpp:332-362`: 34 rows, today's 26 in their order, then the 8 new ones in the order of
plan §3.4, each `On::Ui` with `needsPlugin` true; the two error names with codes -32021 and -32022;
`slate_drawn_test.cpp:160,168,176`: host version `0.3.0`.

**Implementation:** the class declarations of plan §3.1 and §3.2 verbatim, all bodies placeholders; `host/CMakeLists.txt`:
two sources, link `krate_presentation_vst3`, version `0.3.0`; both test lists. Declarations only: the two hooks of
`PluginSession` (`onInstanceReady`, `beforeInstanceRelease`), `PluginUiCalls::setRemovedObserver`, and the two members of
`HostMethods`. Until T032 a `presentation.*` request answers `presentation_not_supported` and `rung` stays 1, so the
running host stays inside the schema of T002.
Test support headers, frozen here:
- `TestDoubleOptions::presentation` (absent, refuses major 1, scripted) and `TestDoublePresentation`: scripted answers per
  operation, `sendEvent(json)`, `sendBurst(n)`, `calls()` as `{operation, thread}`;
- `loadFixtureCore()` in `HostSessionFixture`, with `newestController()` (it changes with `state.reset`) and the seams
  through `FixtureTestAccess`;
- `HeadlessEditor`: attach and remove through `PluginUiCalls`, inside the redirected settings.

`FixtureViewHost` gains the three functions and `FixtureViewState` the four members of plan §3.15, with neutral bodies in
the implementing classes, so that T016 compiles. Its "Frozen" comment names this phase as the next owner.
**Gate:** NATIVE. This task runs one capped build itself; the opt-in host files are T040's. Expected reds: none.

---

## G3: Cases, contracts, pure parts, tools [P]

T012 to T016 write C++ cases only and are red at the gate (table above). They never build; they read the headers of T004.
All of them carry the tags of plan §7.5 and scale nothing down.

### T010 [P]: The scripted presentation double

**Files:** `host/tests/test_double_plugin.cpp`. **Needs:** T004. **Serves:** SC-001, SC-003 to SC-006.
**Test:** the double checks itself, because a wrong double would prove nothing. `TestDoublePresentation::selfCheck()` passes
every scripted document through the decoder of `presentation_wire_codec.h`; T012, T013 and T014 `REQUIRE` it at the start of
each case that uses the double. Event numbers rise, and an event before the negotiation is a recorded error, not a crash.
**Implementation:** `IPresentationTransport` support behind `TestDoubleOptions::presentation`: absent (no interface),
refusing major 1, or scripted. It records `{operation, thread}` per call in order and answers from the script, else from a
small valid default. The planted invalid document of SC-005 is the only one that skips the self-check, by its own option.
**Gate:** NATIVE at the group.

### T011 [P]: The fixture core in the host tests, and the headless editor

**Files:** `host/tests/host_test_support.cpp`. **Needs:** T004. **Serves:** SC-002, SC-003, SC-006.
**Implementation:** `loadFixtureCore()`: an in-process factory over `krate_demo_fixture_core` through
`HostTestAccess::loadFromFactory`. It keeps the newest controller, because `state.reset` makes another one, and hands its
seams out through `FixtureTestAccess`. `HeadlessEditor`: the view attached without a window through `PluginUiCalls`, as
`settings_test.cpp:104-128`, always inside `ScopedSettingsDirRedirect` and `ScopedUserProfile`. Its removal goes through
`PluginUiCalls::removed`. The teardown order holds with an editor left open.
**Test:** `KrateDemoHost_PresentationSupportLoadsFixtureCore`, in `presentation_wait_test.cpp`, is T013's first case.
**Gate:** NATIVE at the group.

### T012 [P]: Cases: discovery, the eight operations, events, no API

**Files:** `host/tests/presentation_test.cpp`. **Needs:** T004. **Proves (red):** SC-001, SC-002, SC-004, SC-005; FR-013.
**The cases**, exactly the names of plan §7.2, one bullet of the SC per `CHECK`:
- `KrateDemoHost_PresentationDiscoversSchema` (fixture bundle, no editor): exactly the 8 element IDs: today's five and
  `controls.tone_panel`, `about.scroll_area`, `about.notes_region`.
- `KrateDemoHost_PresentationSchemaCache` (double): 0 further calls on the second `getSchema`; exactly 1 after
  `schema_changed`, after `state.reset`, after unload and load.
- `KrateDemoHost_PresentationEightOperations`: each method succeeds with a headless editor.
  `…NeedsEditor`: each that needs one answers `editor_unavailable` without it. An unknown element answers
  `unknown_element`, and the document equals the plugin's own member for member.
- `KrateDemoHost_PresentationTextIsSemantic`: a scanner over every captured request, response, error and
  `presentation.events`: none of the framework names of SC-002 and no address in either form. Both planted address forms
  are found by the scanner, and a SHA-256 in an older message is not scanned.
- `KrateDemoHost_PresentationEventBatches` (5000 in order, at most 512 each), `…EventOverflow` (9000: 8192 and `dropped`
  808), `…NoCallFromEvent` (the double sees 0 calls while it delivers).
- `KrateDemoHost_PresentationNotSupported` (`plugin.load` succeeds; `supported: false`, `no_interface`; the seven others
  `presentation_not_supported`), `…UnsupportedVersion`, `…BadDocument` (`presentation_transport_failed`).

**Gate:** NATIVE at the group.

### T013 [P]: Cases: waiting

**Files:** `host/tests/presentation_wait_test.cpp`. **Needs:** T004. **Proves (red):** SC-003.
**The cases:** `KrateDemoHost_PresentationSupportLoadsFixtureCore` (T011: the core loads, a seam set through the newest
controller is seen after `state.reset`), then `…WaitEnds`, `…WaitKeepsAnswering`, `…WaitTimesOut`, `…WaitEditorClosed`,
`…WaitUnknownAndEnded`, `…WaitAfterStateReset`, `…ResetCancelsUnfinished` with every bar of SC-003 and of plan §7.2's row:
- `WaitEnds`: the line with the operation's end event stands before the answer line (PD3, R1);
- `WaitKeepsAnswering`: 20 of 20 `host.ping` answered while the wait is pending, a check of order, not of time;
- `WaitTimesOut`: `timed_out` and an operation that is still unfinished; no assertion on time;
- `WaitUnknownAndEnded`: `refused` with `invalid_action_arguments`; an ended one at once; `timeoutMs` 1 and 60000 accepted,
  0 and 60001 refused with -32602;
- `WaitAfterStateReset`: the held wait ends with `presentation_transport_failed`; the first operation of the new instance
  **has the same identifier** as the first of the old one (a `REQUIRE`), is held by a 60 s delay, and a 1 ms wait on it
  answers `timed_out` with a status that is not an end status (R14);
- `ResetCancelsUnfinished` (double): exactly one `cancel_operation` before `reset_presentation_state`; 0 with nothing
  unfinished; 0 when the editor closes.

**Gate:** NATIVE at the group.

### T014 [P]: Cases: the audio is left alone

**Files:** `host/tests/presentation_audio_test.cpp`. **Needs:** T004. **Proves (red):** SC-006.
**The cases:** `KrateDemoHost_PresentationLeavesAudioAlone` (fixture bundle, headless editor, realtime pacing, 2000 blocks
of 128 at 48 kHz, a gain ramp and notes uploaded before the start, 200 operations one after another): all 200 `completed`;
at least 100 end while the processed block count is above 0 and below 2000; the delivery log equals that of the same run
without operations in entries, offsets and order; the outputs null at -80 dB or lower through `null_depth.h`.
`KrateDemoHost_PresentationCallsOnUiThread` (double): 0 calls from another thread. No assertion on time in either.
`KrateDemoHost_PresentationRealtimeBound` with tags `[krate-demo][host][performance]`: 0 skipped blocks and the lateness
bars of `pacing_test.cpp:269`, read from the same constants. **No agent runs it** (lane B12).
**Gate:** NATIVE at the group.

### T015 [P]: Cases: a real window (hidden)

**Files:** `host/tests/presentation_window_test.cpp`. **Needs:** T004. **Proves:** SC-003 and SC-028 window parts, in C12.
**The cases**, both `[.][krate-demo-host-window]`: `KrateDemoHostWindow_PresentationEditorClosed` (fixture core, a 60 s
delay; right before each close a 1 ms wait must answer `timed_out` with a status that is no end status; sections
`editor.close` and `WM_CLOSE` sent to the test's own window as `window_test.cpp:196-208`; both end `cancelled`,
`editor_closed`). `KrateDemoHostWindow_CloseDuringHighlight` (fixture bundle, three notes sounding, `WM_CLOSE` while a
highlight shows): processing goes on; after `transport.panic` no note is held; the 100 ms that start one plugin tail after
the panic are at or below -100 dBFS RMS, by the metric of `stop_test.cpp`.
**Gate:** NATIVE compiles it at the group. No agent runs it.

### T016 [P]: Cases: the fixture's panel and scrolling

**Files:** `fixture-plugin/tests/fixture_panel_scroll_test.cpp`. **Needs:** T004. **Proves (red):** SC-024.
**The cases**, `[krate-demo][fixture][panel]`: `KrateDemoFixture_PanelExpandCollapse` (view state and reported `expanded`
agree after each; the region shows and hides), `KrateDemoFixture_PanelRefusesOpen` (the property `open` is refused on the
panel with the contract's code), `KrateDemoFixture_ScrollToRegion` (region out of view, then in view; `scrollFraction`
changed; a state event for it), `KrateDemoFixture_ResetRestoresPanelAndScroll`.
**Gate:** NATIVE at the group.

### T017 [P]: Host port and rung 2

**Files:** `src/host/{presentation-api,client,adapter}.ts`, `src/presentation/index.ts`; new
`tests/unit/host-presentation-api.test.ts`; `tests/unit/presentation-adapter.test.ts`. **Needs:** T002, T003.
**Proves:** SC-008; FR-014 to FR-017.
**Failing test first:** each of the eight calls sends its method with `{ request }` and returns `PluginAnswer`,
`CapabilitiesAnswer` or `WaitAnswer`; a contract error is a value; a host error is a rejection with `HostAdapterError`.
With rung 1 each call rejects `unsupported` with `{ rung: 2, answer: 'not_available', hostVersion }`, the call log is empty,
and window operations still work. Rungs 3 and 4 are refused by name. After a failed rung-2 call the log holds no call on
another rung. A 60000 ms wait on the fake clock does not end a host that lives; a host that stops answering is ended at
`timeoutMs` plus the default.
**Implementation:** plan §3.5 and §3.6.
**Gate:** ORCH.

### T018 [P]: The pure presentation state

**Files:** `src/validator/presentation-state.ts`; new `tests/unit/presentation-state.test.ts`. **Needs:** T003.
**Serves:** SC-010, SC-015, SC-035.
**Failing test first**, on schemas built in the test: ancestors nearest first; a tab group by parent; `defaultTabs`,
`defaultExpanded` with an absent default as false (only for a panel or section that can collapse, FR-026); `pageTabs` outermost first, and `undefined` for a page without a tab, for
an element of the page's ID that is no tab, and for a tab without `select`; `applyToView` for each `ViewStep`, and
`select_page` of a nested page under a hidden page; `visibleIn` naming the tab or the panel that is needed, outermost
first; a panel is not inside itself. `highlightsAt`: counts at `t + d + 300`, not at `t + d + 301`; without a duration
until removed; a second highlight of one element replaces the first.
**Implementation:** plan §3.8 first block. Pure: it imports validator types only (a test reads its import lines).
**Gate:** ORCH.

### T019 [P]: Execution log and run record

**Files:** `contracts/execution/{execution-log,run-record}.schema.json`, `contracts/execution/fixtures/**`,
`contracts/execution/execution-contract.test.mjs`; `src/engine/execution-log.ts`; `src/engine/categories.ts` (the closed
list `WarningName` only); `tests/unit/engine-log-view.test.ts`; new `tests/unit/engine-log-presentation.test.ts`.
**Needs:** T003. **Proves:** SC-020 (execution); FR-037, FR-047, FR-048, FR-051, FR-069 (shapes).
**Failing test first:** contract test: a new valid log with 8 steps, the three states, an action with
`live.presentation`, a finding with `presentation`, and `presentationReset` `ok`; the same with each of the four new
warning names in log and run record; logs written before this phase stay valid; 7 or 9 steps, an unknown step name, an
unsorted-members copy with an unknown member, and a `presentationReset` outside the list are refused
(`cleanup-presentation-reset.json` changes to that). The run record's `cleanup` copy equals the log's, seven steps.
`engine-log-presentation`: `buildExecutionLog` writes the new members in the schema's order; two logs that differ only in
step times, `operationId` and `completedAt` have equal deterministic views; a differing `verifiedState` does not.
**Implementation:** plan §4.5, §3.13's table of `presentationReset` values, PD12, PD14.
**Gate:** ORCH.

### T020 [P]: Snapshot schema and the check before writing

**Files:** `contracts/plugin-metadata/{plugin-metadata.schema.json,plugin-metadata-contract.test.mjs}`, its `fixtures/**`;
`src/metadata/{presentation-check,schemas}.ts`; new `tests/unit/presentation-check.test.ts`;
`tests/unit/metadata-schemas.test.ts` when it pins the file list. **Needs:** T003. **Serves:** SC-009; FR-018, FR-019.
**Failing test first:** contract: a snapshot with `presentation` is valid, today's stays valid, one with a member of
`presentation` missing or extra is refused. `presentation-check`: a good pair gives `[]`; one case for each defect of
FR-019: another plugin ID; the two documents disagree; a missing parent; a cycle; a tab group with no default and one with
two; an unknown `relatedParameters` entry; an error document in place of either answer. Each names the element where
there is one. The check calls `presentationIntake`; it does not copy it.
**Implementation:** plan §3.7, §4.3. `src/metadata/schemas.ts` adds the presentation schemas that the new `$ref`s reach.
**Gate:** ORCH.

### T021 [P]: Catalog schema and `AUTHORING.md`

**Files:** `contracts/catalog/{catalog.schema.json,catalog-contract.test.mjs}`, its `fixtures/**`;
`src/authoring/catalog-schema.ts` when its file list changes; `authoring/AUTHORING.md`; `tests/unit/authoring-doc.test.ts`.
**Needs:** T003. **Serves:** SC-012; FR-027 (last sentence), FR-030.
**Failing test first:** the contract test with the three optional members, a new valid fixture that has them (a tab with
`default.selected`, a panel with `default.expanded`, a nested element), today's fixtures valid and unchanged, and invalid
ones for a planted `x`, `label` in place of `name`, `maxHighlights` 0 and an unknown member of `default`.
`authoring-doc.test.ts`: the table under "Reading catalog.json" covers the new members; a new heading "Reading the elements"
says what `default`, `parent`, `actions`, `highlightStyles` and `maxHighlights` mean for the author, and that an element on
a tab that is not selected, or in a collapsed panel, cannot be used before that is changed.
**Implementation:** plan §4.3 (a closed `$defs/element` of its own), §3.9. No constraint is added to the eleven.
**Gate:** ORCH.

### T022 [P]: The example presentation documents

**Files:** `tests/fixtures/demo-files/example/presentation-schema{,-major2,-other-plugin,-malformed}.json`; new
`tests/fixtures/demo-files/example/presentation/{schema,capabilities}.json`; `tests/helpers/demo-files.ts`;
`tests/unit/demo-fixtures.test.ts`. **Needs:** T003. **Serves:** SC-010, SC-011, SC-015 to SC-017.
**Failing test first**, in `demo-fixtures.test.ts`: `main.filter_tab` of the old document has `default: { selected: true }`
and each variant still differs in one member only; both new documents validate under the contract and name the example
plugin; the new schema has the elements of plan §4.4: `page.main` (default) and `page.filter` as top tabs whose IDs are
pages of the example snapshot, the nested `main.filter_tab`, `filter.cutoff_control`, a popup, a tooltip element, a panel
that is collapsed by default with an element inside it, a scroll container with a region; every `relatedParameters` entry is
a parameter of the example snapshot; the capabilities give a highlight limit and `state_restoration`.
**Implementation:** the documents; `CONTEXT_MEMBERS` and `loadRuleFixture` accept `presentationCapabilities` as a file name,
like `presentationSchema`; one new export `presentationContext(overrides?)`, an `ExampleContext` with both new documents.
**Gate:** ORCH.

### T023 [P]: The scripted plugin behind the fake host

**Files:** new `tests/helpers/fake-presentation.ts`; `tests/helpers/fake-engine-host.ts`; new
`tests/unit/fake-presentation.test.ts`. **Needs:** T002, T003. **Serves:** SC-009, SC-014 to SC-019, SC-021, SC-031 to
SC-033, SC-036.
**Failing test first:** through the fake host's transport: capabilities, schema, state; an action that takes its scripted
delay on the fake clock gives state events, then the end event, then the answer of a wait; per-operation delay, contract
error, `failed` end, `completed` with a state that disagrees, never ending; an event without an operation; a notification
with `dropped`; `state.reset` starts a new instance: identifiers and `schemaGeneration` start at 1 again; a session without
the API; every document it sends passes the contract schemas.
**Implementation:** a class with a small state model (tabs, popups with at most one open, tooltips, panels, highlights with
durations, one scroll container) over a schema that the test gives, and a call list with sample and time.
`fakeEngineHost({ presentation })` wires it per session through T002's hook. Without the option nothing changes.
**Gate:** ORCH.

### T024 [P]: The MCP rule, the roots of both checks

**Files:** `tools/lint-demo-no-ai.js`; `probes/checks/{no-input-injection,no-ai-no-network}.mjs` and their `.test.mjs`; new
`tests/unit/probe-checks.test.ts`. **Needs:** T001 (the evidence directory exists). **Proves:** SC-022 (check), SC-023
(lints); FR-061, FR-062.
**Failing test first:** the lint's self-test: a file name with the word `mcp`, a file that holds either method name, each in
`src/`, `fixture-plugin/`, `host/` and `probes/`, are hits of the rule `mcp-server`; `node_modules` and a name that only
contains the letters are not. `probe-checks.test.ts`: both checks and both `--self-test` runs exit 0, started with
`process.execPath` from the repository root (PD20), and the printed roots contain the new ones.
**Implementation:** plan §8.3: the rule reads everything under `apps/krate-demo/` outside `node_modules`, for this rule
only; its strings are built from fragments. Roots: `apps/krate-demo/host/src` (`.cpp`, `.h`) and
`specs/krate-demo-phase12/evidence` for the first check, the second for both. No new exception. A hit in existing code is
reported, never excused by a looser rule.
**Gate:** ORCH, TOOLING.

### T025 [P]: Lane B12, the null, the lane helpers

**Files:** new `specs/krate-demo-phase12/evidence/{lane-common,lane-b12-build,null}.mjs`,
`specs/krate-demo-phase12/evidence/{lane-b12,null}.test.mjs`. **Needs:** T001. **Proves:** SC-029 (script); lane B12.
**Failing test first** (`node --test`, nothing is started): the B11 record check of plan §10 refuses a record that has not
passed, a `bundleCheck.exitCode` of 0 or 2, a red pluginval, another SHA-256, and a non-empty diff under
`plugins dsp cmake extern CMakeLists.txt`; an install switch that is ON; two listings that differ; a log without the compile
line of one changed C++ file. `null.mjs` on generated arrays: equal takes, a -70 dB and a -90 dB difference, the worst
channel counts, a channel below -60 dBFS fails, alignment at `contentStartSample`.
**Implementation:** plan §10 "B12, in order". `lane-common.mjs` re-exports
`specs/krate-demo-phase11/evidence/lane-common.mjs` and defines its own `RECORDS_DIR` and `phaseBase()`. `null.mjs` keeps
the form of `specs/krate-demo-phase10/evidence/null.mjs`. Exit 0, 1 or 2; the last line names the verdict; `busyMachine()`
first.
**Verify:** `node --test specs/krate-demo-phase12/evidence/lane-b12.test.mjs specs/krate-demo-phase12/evidence/null.test.mjs`,
`node --check` of all three. **Gate:** none of its own; `probe-checks` covers the folder. The lane itself: **deferred to the
main loop at close: run `node specs/krate-demo-phase12/evidence/lane-b12-build.mjs`**.

### T026 [P]: Example names and the examples that fit

**Files:** `src/authoring/examples.ts`; `tests/unit/authoring-examples.test.ts`. **Needs:** T003. **Serves:** SC-012;
FR-033.
**Failing test first:** `fileNameOf` gives `action-presentation-<action>.json` for a presentation kind and
`action-select_page.json`; the name check accepts both and still refuses `action-foo.json`. `fittingExamples` with a
catalog without elements drops every file with `select_page`, `presentation`, `entry.pageId` or `entry.panels`, keeps the
others in order and byte for byte, and drops nothing when the catalog has elements.
**Implementation:** plan §3.9. Coverage still follows the catalog's `supported` kinds, so nothing changes for a catalog
without elements.
**Gate:** ORCH.

---

## G4: Native implementation, validator inputs, metadata, CLI [P]

T030 to T033 turn G3's red C++ cases green at this group's gate. They do not build; they read each other's frozen headers.

### T030 [P]: The bridge

**Files:** `host/src/presentation_bridge.cpp`. **Needs:** T004, T010, T012 to T014. **Proves:** SC-001, SC-004, SC-005,
part of SC-003 and SC-006; FR-001 to FR-008.
**Implementation:** plan §3.1 word for word: attach (four outcomes, none fails `plugin.load`), detach in its five steps,
`invoke` through `invokeRaw` with the decoder and the table of answers, the schema cache, `reset` cancelling only what is
unfinished, `editorRemoved` reading the records, the receiver that only decodes, marks and queues, `flush` with chunks of
512 and ends **after** the events (PD3), 256 kept ended operations, one log line per call into the plugin (PD6). UI thread
only; no lock is shared with the audio thread.
**Gate:** NATIVE.

### T031 [P]: The eight methods and the wait

**Files:** `host/src/presentation_methods.cpp`. **Needs:** T004, T012, T013. **Proves:** SC-002, SC-003; FR-009 to FR-011.
**Implementation:** plan §3.2 and §3.4: every handler calls `flush` first; a malformed `params` is -32602 with its path;
the wait's four steps with `RpcServer::addPending` and `completePending`; the deadline noticed on the IPC thread by one
atomic and answered on the UI thread (PD4); no waiter answers twice.
**Gate:** NATIVE.

### T032 [P]: Wiring, and the adapter boundary as a source rule

**Files:** `host/src/{host_methods,plugin_session,plugin_ui_calls,host_app}.cpp`; `host/tests/host-source-rules.test.mjs`.
**Needs:** T004. **Proves:** SC-005 (load), FR-001, FR-004, FR-005, FR-010, FR-012.
**Failing test first:** rule test 9 of plan §3.3: a planted `PresentationHostAdapter` in `host_methods.cpp` is one hit, in
the two bridge files none, in a comment none; test 1 also demands that both bridge files exist.
**Implementation:** plan §3.1 "Attach": `onInstanceReady` at the end of `setupInstance` after the dump is published,
`beforeInstanceRelease` as the first statement of `releaseInstance`; `setRemovedObserver` called at the end of `removed()`;
`HostApp` sets hooks and sinks once; `handleOnUi` routes `presentation.*`; `pollOnIpc` calls the methods' poll after the
loop's; `capabilities()` reports `{"rung", 2}`. On shutdown the detach runs before the pending requests are answered.
**Gate:** NATIVE.

### T033 [P]: The fixture plugin: panel, scroll container, sidecar

**Files:** `fixture-plugin/src/{fixture_provider,fixture_controller,fixture_overlays,fixture_snapshot,fixture_editor}.{h,cpp}`,
`fixture-plugin/src/{fixture_ids,fixture_view_host}.h`; `fixture-plugin/tests/{fixture_schema_test,fixture_bundle_test}.cpp`
and the other existing fixture cases that name the plugin ID, the parameter `gain` or five elements;
`tests/fixtures/metadata/fixture-sidecar.json`; `tests/helpers/metadata-fixtures.ts`;
`tests/unit/{metadata-references,metadata-sidecar,host-adapter}.test.ts` where they name the fixture's page (the tests of
the command, the generator and the diff are T035's in this group). **Needs:** T004, T016. **Proves:** SC-024, SC-001 (8 elements); FR-058 to FR-060.
**Failing test first:** `KrateDemoFixture_GatedSchemaHasFiveElements` becomes `KrateDemoFixture_GatedSchemaHasEightElements`
with the table of plan §3.15 as its expectation; revision 2 in the two files of correction 2; plugin ID `fixture`, probe
variant `fixture_probe`.
**Implementation:** plan §3.15. Read the constructor and `makeRectVisible` of
`extern/vst3sdk/vstgui4/vstgui/lib/cscrollview.h` before use; when the view needs a window, use R7's fallback. The views are
built in code, both `.uidesc` files stay byte-equal, and only the comment on `kMaxHighlights` changes. `open` is accepted
on a popup only. The sidecar is the JSON of plan §3.15 with both `page` values and `relatedPageIds`.
**Gate:** NATIVE, ORCH.

### T034 [P]: Validator context, report and tables

**Files:** `src/validator/{gate,report,tables,presentation-intake,schemas}.ts`;
`contracts/validation-report/{validation-report.schema.json,validation-report-contract.test.mjs}`, its `fixtures/**`;
`tests/unit/{validator-tables,validator-intake,validator-report}.test.ts`; `tests/unit/validator-schemas.test.ts` when it
pins a list; new `tests/unit/validator-context.test.ts`. **Needs:** T018, T022. **Proves:** SC-020 (report), part of SC-012
and SC-031; FR-029, FR-031.
**Failing test first:** a report of a run with an accepted schema has `presentationSchema` with the three members, one
without has none; an older report stays valid, a fourth member is refused. `ValidatedDemo.presentation` holds schema,
limit and capabilities; capabilities of another plugin refuse the intake; without capabilities the limit is `null`.
`tables(snapshot).presentation`: elements in the schema's order with the members of plan §3.8, styles, limit; `supported`
per FR-031 for a snapshot with the documents of T022, for one whose schema offers no `scroll_to` (that action is not
supported), for one without `highlighting`, and all false without a schema.
**Implementation:** plan §3.8 "Context and report" and "Tables". The text renderer and every pinned `reject.txt` stay as
they are.
**Gate:** ORCH.

### T035 [P]: The metadata command stores the schema

**Files:** `src/metadata/{generate,diff}.ts`, `src/cli/metadata.ts`; new `tests/unit/metadata-presentation.test.ts`;
`tests/unit/{metadata-command,metadata-generate,metadata-diff,parts}.test.ts`. **Needs:** T017, T020, T023. **Proves:** SC-009; FR-018 to FR-020.
**Failing test first:** with the scripted plugin the snapshot holds both answers unchanged; two generations are byte-equal;
no `editor.open` is sent; without the API the snapshot equals today's byte for byte and the command prints
`the plugin has no Presentation API: the snapshot has no presentation schema`; each defect of FR-019 ends with
`presentation_schema_invalid`, names the element, and the directory listing with hashes is unchanged; the change report
between two schemas names one added, one removed and one changed element by ID. `parts.test.ts`: every parts hash is the
same with and without `presentation`. The three older metadata tests also follow T033's two
pages and the one new host request, and change in nothing else.
**Implementation:** plan §3.7. `src/project/parts.ts` is not touched.
**Gate:** ORCH.

### T036 [P]: The tracker, expected states, restore requests

**Files:** `src/engine/presentation-tracker.ts`; new `tests/unit/engine-presentation-tracker.test.ts`,
`tests/unit/engine-presentation-restore.test.ts`. **Needs:** T018. **Serves:** SC-015, SC-019, SC-033, SC-036; FR-041,
FR-046, FR-048, FR-069.
**Failing test first:** `expectedState`: one row per row of FR-041, agreeing and disagreeing, and the text names what
disagreed; `reset` compares with the defaults. `changedVisibly`: true for a visible element before or after, for a change
of `visible` itself; false for a hidden nested tab, a panel on a hidden page, an operation without events. `takeUnexpected`:
one entry per element with properties, count, first and last time; none for the engine's own operations, for a `visible` or
`available` flip alone, for an expected expiry no earlier than `notBeforeMs`; one for an earlier removal. `needsResync` and
`resync` as plan §3.12 "Dropped events". `restoreRequests`: ancestor tabs before what they show, at most 64 changes per
request, the captured selections last, for a nested tab and an expanded hidden panel (SC-019, vitest part).
**Implementation:** plan §3.12 and the last paragraph of §3.13's reset part. No clock, no host call.
**Gate:** ORCH.

### T037 [P]: Retry verdicts and failure outcomes

**Files:** `src/engine/{categories,failure}.ts`; `tests/unit/{engine-categories,failure}.test.ts`. **Needs:** T019.
**Serves:** SC-018; FR-050.
**Failing test first:** `retryVerdictOf` for all ten contract codes, for `action_failed` and `entry_state_failed` alike, and
for a failure without a code (today's `retryClassOf` for every existing category); a mapped type makes a new code a type
error. `failureOutcome` keeps its signature and today's outputs.
**Implementation:** the verdict table of plan §3.13.
**Gate:** ORCH.

### T038 [P]: The walk over a segment

**Files:** `src/validator/presentation-walk.ts`; new `tests/unit/presentation-walk.test.ts`. **Needs:** T018, T022.
**Serves:** SC-010, SC-035; FR-022, FR-023, FR-025, FR-026, FR-068.
**Failing test first**, one `it` per bullet of SC-010 that needs the view, and per sentence of SC-035: hidden page refused,
accepted after `select_page`, after `select`, through `entry.pageId`; a nested page under another top page; a `select` of
the nested tab alone only with a visible parent; collapsed panel and its six ways to change; `entry.panels` judged by tabs
only; a page without a tab with exactly the pages that have one; `clear_all_highlights` without `highlighting`; N accepted
and the next refused with the names of those showing; free after each of the six ways, refused at 300 ms past an end and
accepted at 301; a second highlight of one element adds none; collapsing frees none; an action with a problem is not
applied and nothing throws. `followView` gives the view before each action.
**Implementation:** plan §3.8 "The walk", "Highlight count", correction 6. It returns problems, not findings, and imports
only `presentation-state.ts` and validator types.
**Gate:** ORCH.

### T042 [P]: `krate-demo presentation <operation>`

**Files:** `src/cli/{presentation,presentation-args}.ts`; new `tests/unit/{presentation-cli,presentation-usage}.test.ts`.
**Needs:** T017, T023. **Proves:** SC-021 (vitest); FR-054 to FR-057, FR-070.
**Failing test first:** `presentation-usage`: the option table of plan §3.14 with one refused case per option that does not
fit, malformed `--change` and `--before`, `--hold-ms` 0 and 60001, `--timeout-ms` 0 and 60001, 65 changes, an unknown
operation that lists the eight: all exit 2. `presentation-cli`, on the fake clock: every exit code of FR-056; hosts started
0 when the run configuration or its `seeds` member is missing, and 1 with an empty list; the seeds and `zoomSeed` reach the
session; a live lock gives 6; the project listing with hashes is equal before and after; the printed document has the
first answer and the final record; `failed`, `cancelled` and a time-out exit 1; a failing `--before` step ends the command
before the next; every step is waited for except the last before `wait_for_presentation_operation`; with `--hold-ms` the
reset goes out no sooner than that after the wait; without the API `get_presentation_capabilities` exits 0 with the empty
report and every other operation 1; the temporary session directory is gone after success and named on stderr after a host
failure; SIGINT gives 5.
**Implementation:** plan §3.14, PD15. It uses `requireCurrentInputs`, `readLockState` and `PresentationAdapter.api`, never a
host method directly.
**Gate:** ORCH.

---

## G5: Both sides together (sequential)

### T040: HOST-REAL, then the two committed snapshots

**Files:** `tests/fixtures/demo-files/fixture-reference/{plugin-metadata.json,README.md}`; new
`tests/fixtures/demo-files/profundum/plugin-metadata-presentation.json`; `tests/fixtures/demo-files/profundum/README.md`;
`tests/unit/reference-files.test.ts`; `tests/host-real/{metadata-fixture,metadata-profundum}.test.ts`; new
`specs/krate-demo-phase12/evidence/records/snapshots.md`; and, only for a defect that the real pair shows, the C++ or
TypeScript file of G3 or G4 that holds it. **Needs:** G4 green. **Proves:** SC-009 on the real fixture; FR-059, FR-067.

**Failing test first:** `metadata-fixture.test.ts` asserts the stored schema (8 elements, revision 2, plugin ID `fixture`,
both capabilities documents) and no editor; `metadata-profundum.test.ts` asserts `presentation` with 275 elements (typecheck
only here: CI runs it); `reference-files.test.ts` gets the new hash of the fixture snapshot, and a new case: the second
Profundum snapshot has the hash of its README, and its `presentation` passes `presentationProblems` with `[]`.

**Steps:**
1. The capped build (nothing to compile after a green gate), the gate with `KRATE_DEMO_HOST_MESSAGE_DIR` set to a new empty
   directory, then HOST-REAL. Exactly 1 skipped. Every message line of the C++ tests passes the contract schemas here for
   the first time: a mismatch is a defect of G4 and is fixed at its cause.
2. The fixture's snapshot with the commands of `specs/krate-demo-phase10/evidence/records/fixture-snapshot.md` steps 3 ff.,
   project under `F:/tmp/krate-demo-phase12/`. Generated twice, byte-equal. `demo.json` still validates with 0 errors.
3. Profundum: compare the module's SHA-256 with the B11 record. A difference: **STOP** (blocked, "run lane B11 again").
   Then `krate-demo init` and `metadata` with `plugins/profundum/demo/metadata.json` as the sidecar, through
   `runWithProfile` of Phase 11's `test-profile.mjs` (a seeded profile; the seed is unchanged afterwards). No editor opens.
   Copy the snapshot; put its hash, size, plugin version and origin into the README. The existing
   `plugin-metadata.json` stays byte-equal: it is the snapshot without a schema.
4. `snapshots.md`: HEAD, commands, exit codes, all hashes, the last lines of the gate and of HOST-REAL.

**Gate:** ORCH, and NATIVE when C++ changed.

---

## G6: Format step, stage 2, engine operations [P]

### T050 [P]: Demo file, rules and `FORMAT.md`, in one step

**Files:** `contracts/demo-file/{demo-file.schema.json,demo-file-contract.test.mjs}`, its `fixtures/**`; `src/validator/{rules,semantic-host,
semantic-references,semantic,host-profile,schemas,types}.ts`; `authoring/FORMAT.md`;
`tests/fixtures/demo-files/rules/{element_unavailable,too_many_highlights}/**` (new), the rule directories of plan §7.4;
new `tests/fixtures/demo-files/example/show-filter-cutoff.json`; new
`tests/unit/{validator-presentation,validator-highlights,show-filter-cutoff}.test.ts`;
`tests/unit/{validator-host,validator-profundum,validator-shapes,validator-tables,validator-registry,validator-references,
validator-semantic,schema-findings,host-profile,format-doc,limits-schema,pack-schema}.test.ts` as plan §7.4 allows.
**Needs:** T034, T038, T040. **Proves:** SC-010, SC-011, SC-035; FR-021 to FR-028, FR-068. This is the one task that changes
the demo-file schema: schema, rules, format text and examples move together (FR-027).

**Failing test first:**
- `validator-presentation.test.ts`: one `it` per bullet of SC-010 on whole files, with rule, path and `allowed` of plan §3.8:
  every rule has the path of the table; `unknown_page` alone for a page that does not exist; the hint of
  `presentation_unavailable` names both causes; a file with a state, schema, capabilities, set-state or wait action is
  refused by the schema; a duplicate member of `entry.panels` is `duplicate_id` at the second (PD19). FR-059: against the
  regenerated `fixture-reference/plugin-metadata.json`, `select_page` of both pages validates.
- `validator-highlights.test.ts`: the boundary at 300 ms; a sweep over hold lists that compiles each accepted file and
  recounts, never above N.
- `format-doc.test.ts`: 58 rules, 13 worked examples (ten element actions, two element-less, `select_page`) with 0 findings
  against `presentationContext()`; `REFUSED_TYPES` is gone; the chapter "Failed actions", read alone, names `entry.pageId`,
  `entry.panels`, the contract's error code and the engine's four reasons; the scroll example scrolls before it highlights.
- `show-filter-cutoff.test.ts`: validates and compiles; its five actions have the types, order and values of FR-028.
- `demo-file-contract.test.mjs`: valid and invalid fixtures for both entry members (65 panels, an extra member, no
  `expanded`), and today's fixtures unchanged;
- the rule harness finds an accept and a reject for each of the 58 rules.

**Implementation:** plan §4.4 (schema and the `FORMAT.md` edit table), §3.8 "Rules"; `presentationFindings` maps the walk of
T038; the element checks run first, also for `entry.panels` with `expand` or `collapse` as the action. `HOST_PROFILE` flips
to rung 2 and page selection. The trigger text of `duplicate_id` names the new case. The Report chapter names
`presentationSchema`. Then `npm run pin:reports`: read the diff; only the files of plan §7.4 may change, anything else is a
STOP (R10). All examples that plan §4.4 lists still validate, and every earlier fixture keeps its verdict except those of
§7.4.
**Gate:** ORCH.

### T051 [P]: `run`: stage 2 as a function

**Files:** `src/engine/run.ts`; new `tests/unit/engine-presentation-schemas.test.ts`; engine tests of correction 2's last
row. **Needs:** T034, T017, T023. **Proves:** SC-031 but for "requests carry"; FR-035, FR-039 (stage 2), part of FR-052.
**Failing test first**, with the scripted plugin and a file without presentation actions: another live revision gives one
warning `presentation_schema_differs` with both revisions, once per run, and the report names the live identity; other
content with equal numbers gives it too; equal schemas give none. With a file that names an element the live schema lacks:
exit 1, a validation failure, 0 recordings started. A plugin without the API: a file with presentation actions is refused,
one without runs. `revalidate` called through the context calls `host.resetToKnownState()` before it asks for the schema
(PD22), and a compile result it replaces is what `ctx.compiled` gives afterwards.
**Implementation:** plan §3.11. The order of steps 7 to 16 of `afterLock` does not change.
**Gate:** ORCH.

### T052 [P]: The engine's presentation operations

**Files:** `src/engine/presentation.ts`; new `tests/unit/engine-presentation-operations.test.ts`. **Needs:** T036, T017,
T023. **Serves:** SC-014, SC-015, SC-019; FR-036 to FR-041, FR-048.
**Failing test first**, against the scripted plugin without a segment: `runInitialSteps` makes the calls of steps 2 to 8 in
order, each changing request with the validated revision and generation, `not_requested` for 6 and 7 when the entry asks for
nothing, and all seven `not_supported` without the API; every row of plan §3.12's two step tables gives its step name, path
and `contractError`. `issueAction` sends the right operation (`select_page`: one request with the tabs outermost first),
waits also when the first answer is terminal, reads the sample after the wait, and queries the state only for
must-complete actions; every row of the action failure table. `resetAndRestore`: the reset, then the restore requests only
with `state_restoration`, then the state; `ok`, `failed` with the difference named, and a nested-tab capture that comes
back.
**Implementation:** plan §3.12 and `resetAndRestore` of §3.13. It re-exports `presentation-tracker.ts`. It never imports
`src/capture/`.
**Gate:** ORCH.

---

## G7: Pack, compiler, sweeps, lane C12 [P]

### T060 [P]: The authoring pack

**Files:** `src/authoring/{catalog,complete,build-pack,export}.ts`, `src/cli/export-pack.ts`; new
`tests/fixtures/authoring/examples/fixture/**`; `contracts/catalog/fixtures/valid/example-catalog.json`;
`tests/unit/{authoring-catalog,catalog-complete,authoring-pack,authoring-pack-refusals,authoring-fixtures,export-pack-cli,
validation-inputs-export}.test.ts`; new `tests/unit/authoring-presentation.test.ts`. **Needs:** T050, T026, T021.
**Proves:** SC-012 (fixture part); FR-030 to FR-034.
**Failing test first:** `authoring-presentation`: from the fixture snapshot of T040 every element and action of the schema
is in `catalog.json`, defaults equal; the highlight styles and the limit equal the capabilities'; every example under
`examples/fixture/` validates with no error, warning or note, and there is one per supported kind; without a schema
`elements` is `[]`, no presentation example is exported, and `export-pack` prints
`the snapshot has no presentation schema: the pack lists no element and no presentation example`. `catalog-complete`: one
mutation per kind of difference, in both directions: element, action, style, default, type, parent, related parameter,
limit; each is named. `export-pack-cli`: the size of `catalog.json` with and without `elements`. The contract fixture
`example-catalog.json` still equals the example pack's catalog (now with `elements: []`).
**Implementation:** plan §3.9.
**Gate:** ORCH.

### T061 [P]: The Profundum examples

**Files:** 11 new files in `authoring/examples/profundum/`: `action-select_page.json`,
`action-presentation-{select,open,close,highlight,clear_highlight,show_tooltip,hide_tooltip,clear_all_highlights,
reset_presentation_state}.json`, `walkthrough-presentation.json`; `tests/unit/authoring-examples-profundum.test.ts`.
**Needs:** T050, T026, T040. **Proves:** SC-012 (Profundum); FR-033, FR-067.
**Failing test first:** every file validates with 0 errors, warnings and notes against the snapshot with a schema; the ten
older files do so against the one without; the supported kinds of the new snapshot are exactly the kinds that have a file;
those of the old one are still the nine; `walkthrough-presentation.json` has at least two segments, narration entries with
references, and uses `select_page`, a popup, a tooltip and a highlight that is cleared.
**Implementation:** element IDs, styles and pages from the committed snapshot only, never from memory. `walkthrough.json`
stays byte-equal (PD16).
**Gate:** ORCH.

### T062 [P]: Compile and cut

**Files:** `src/engine/{compile,pieces}.ts`; new `tests/fixtures/demo-files/example/spanning-actions.json`; new
`tests/unit/engine-compile-presentation.test.ts`; `tests/unit/{engine-pieces,compile}.test.ts`. **Needs:** T050, T022.
**Proves:** SC-010 (`pageTabs`), prepares SC-016, SC-017; FR-021, FR-022, FR-044.
**Failing test first:** `select_page` and `entry.pageId` compile to their tabs, outermost first, and for the fixture
snapshot to exactly the tab of the same ID; `entry.panels` is copied; a page without a tab is an invariant error.
`blockingActions` holds `load_preset`, `select_page`, the eight must-complete element actions and the reset, not highlight,
clear highlight or clear all. A file with only concurrent actions is 1 piece; a must-complete one cuts where it cuts
today. `spanning-actions.json` has the content of plan §7.1's row, validates with `presentationContext()`, and is cut into
more than one piece, each with at least one item. Every compiled fixture without presentation actions is unchanged.
**Implementation:** plan §3.10, PD9, PD10. `#pieceOf` in `segment.ts` is T071's.
**Gate:** ORCH.

### T063 [P]: No coordinate in any contract

**Files:** new `tests/unit/no-coordinates.test.ts`. **Needs:** T050, T020, T021. **Proves:** SC-022 (schema part); FR-061.
**The test:** it walks the demo-file, catalog, snapshot, host-protocol and presentation schemas, follows no `$ref` twice,
and fails on any property with a name of `presentation-api.md:730-733`. The exceptions are the 14 JSON Pointers of FR-061 in
the test; each must still exist. Its own cases plant a property at the root, in a `$defs`, in a `oneOf` branch and in
`items`. Written red with an empty exception list, whose 14 hits are quoted in the notes; a 15th hit is a STOP.
**Gate:** ORCH.

### T064 [P]: No element ID in the application's code

**Files:** new `tests/unit/element-ids.test.ts`. **Needs:** T040. **Proves:** SC-023 (vitest); FR-053.
**The test:** the element and page IDs of both committed schemas (fixture and Profundum) occur in no string of
`src/**/*.ts` or `host/src/**/*.{h,cpp}`, comments stripped; a planted ID is found in a copy of one file of each language; a
non-empty ID list is a precondition of the case. A real hit is a defect of the file that holds it: STOP AND SURFACE.
**Gate:** ORCH.

### T065 [P]: The real round trip (opt-in)

**Files:** new `tests/host-real/presentation-fixture.test.ts`. **Needs:** T052, T040. **Proves:** SC-019 first bullet, in
lane C12.
**The test** throws at collection unless the two host variables are set **and** `KRATE_DEMO_PRESENTATION_EDITOR=1`; its
file name keeps it out of the HOST-REAL command. One editor of the fixture bundle: expand the panel, select
`main.about_tab`; the engine's own code captures; the test selects `main.controls_tab` and collapses the panel; the engine's
`resetAndRestore` runs; every `selected` and `expanded` equals the captured one. Negative control in the same test: after
the reset alone the same comparison fails.
**Verify:** typecheck and eslint. **It opens a window, so no agent runs it. Gate:** ORCH.

### T066 [P]: Lane C12

**Files:** new `specs/krate-demo-phase12/evidence/lane-c12.mjs`, `specs/krate-demo-phase12/evidence/lane-c12.test.mjs`.
**Needs:** T025, T042. **Proves:** the lane's script for SC-003 (window), SC-013, SC-019, SC-021, SC-025 to SC-028.
**Failing test first** (`node --test`, nothing is started): each named check of plan §10's table against a small hand-made
record, one passing and one failing: missing `block` index, a `presentation_call` on another thread, 0 such lines, a
`handler_call_on_audio_thread` line, a must-complete action at 301 ms, `capturedState` unequal to `restoredState`, a
highlight log without `ok`, `scrollFraction` unchanged, an abort before the popup was confirmed, `releasedNotes` not empty,
a `judgement.md` with a missing line and with a no. A check that could not be made is a failed one. Without a B12 record of
HEAD, or with other binaries, exit 2.
**Implementation:** plan §10 "C12, in order" steps 1 to 9 and its check table; `--judge`; `pending-judgement` until then;
every Profundum session with the seeded run configuration, the seed's hash before and after. The abort signal is the
`action_started` event of the action after the `open`, read from `run-events.jsonl`. The OFF bundle is loaded from
`build/windows-x64-release` by path and never built. Demo files come from `evidence/projects/` (T080). Media under
`F:/tmp/krate-demo-phase12/`. No input is generated.
**Verify:** `node --check`, `node --test …/lane-c12.test.mjs`. **Gate:** none of its own. The lane itself: **deferred to the
main loop at close: run `node specs/krate-demo-phase12/evidence/lane-c12.mjs`** on the user's unlocked desktop.

---

## G8: The engine's attempt (sequential, all four edit `segment.ts`)

Every existing engine test stays green in each task: a scripted host without the API must behave as today but for the one
extra request of correction 2. All cases run on the fake clock with the scripted plugin of T023 and the scripted capture.

### T070: Steps before the recording, reset after it

**Files:** `src/engine/{segment,cleanup}.ts`; new `tests/unit/engine-presentation-initial.test.ts`;
`tests/unit/{engine-cleanup,engine-presentation-restore,engine-presentation-schemas}.test.ts`; `tests/helpers/engine-run-context.ts`.
**Needs:** T051, T052, T062, T019. **Proves:** SC-014, SC-019 (vitest), SC-031 (requests); FR-036 to FR-039, FR-048.
**Failing test first:** the calls before `capture.start` are the eight steps in order, for each attempt; the log has the 8
steps with result and time, `capturedState`, `verifiedState`, `restoredState`; one failing step at a time (2 to 8) with
every cause of the step table: 0 recorder starts, step name, path and `contractError` in the finding; without the API the
recorder starts and steps 2 to 8 are `not_supported`; every changing request carries the validated identity. Cleanup: seven
steps in the order of plan §3.13; on success, failure and abort the reset comes after the processing has stopped and before
the editor closes; notes are released before it; the four values of `presentationReset` with their causes; a failed reset
gives `presentation_reset_failed`, keeps the recording and closes the session.
**Implementation:** one function called from `#closeEditor`'s caller on success and from `cleanupAttempt` on failure (§0
row 2). The number of attempts per code is T073's.
**Gate:** ORCH.

### T071: Issue and confirm while recording

**Files:** `src/engine/segment.ts`; new
`tests/unit/engine-presentation-{must-complete,concurrent,schedule}.test.ts`. **Needs:** T070. **Proves:** SC-015, SC-016,
SC-017; FR-040 to FR-044, FR-047.
**Failing test first:** every bullet of SC-015 and SC-016 with its numbers (300 and 301 ms, 50 ms, the reset that waited
200 ms with a `timeoutMs` of at most 100, the reset that is not sent, 650 ms at the end, 1 piece, `show_filter_cutoff` to
the end). SC-017: for every engine fixture that has presentation actions, the uploads put back on the segment's clock equal
those of the copy without them; the set must contain `spanning-actions.json` (uploaded in more than one piece) and
`show-filter-cutoff.json`. A concurrent action has exactly one `action_started`, at its issue; one never issued is
`not_run`. `load_preset` keeps its messages and its category without a code.
**Implementation:** plan §3.12 "The poll loop" and §3.10's table: `blocking`, `concurrent`, `releaseSample`; `#pieceOf` uses
`blockingActions` for piece numbers and returns null for every live action.
**Gate:** ORCH.

### T072: Markers, visible changes, unexpected changes, a closed editor

**Files:** `src/engine/segment.ts`; new
`tests/unit/engine-presentation-{markers,visible-changes,unexpected}.test.ts`. **Needs:** T071. **Proves:** SC-032, SC-033,
SC-036; FR-045, FR-046, FR-069, FR-008 (engine side).
**Failing test first:** every bullet of SC-032, SC-033 and SC-036 and of plan §7.2's row 036: a marker takes the success
sample and none is recorded when the selection fails; the content ends at the later of segment end and last marker; one
`visibleChanges` entry per action that changed something visible, at the issue sample, none for the hidden cases, the two
end cases; `ui_not_updating` through the capture's own verify code; one warning per element and attempt with count and both
times; a notification with `dropped` gives exactly one full state query and one `presentation_events_dropped`; without it
no such query. An `editor.closed` during a highlight: the record is waited for at most 300 ms and wins over `window_closed`
(PD13).
**Implementation:** plan §3.12 "Finish", "Unexpected changes", "Dropped events", "Closed editor".
**Gate:** ORCH.

### T073: Failures, one more attempt, revalidation

**Files:** `src/engine/segment.ts`; new `tests/unit/engine-presentation-failures.test.ts`. **Needs:** T072, T037, T051.
**Proves:** SC-018; FR-049 to FR-052.
**Failing test first:** each row of FR-050: number of attempts and end; `retries` 0 gives one attempt; `retries` 3 with the
same code twice ends after 2; two different codes take one attempt each from the one budget; steps 2 to 8 follow the same
verdicts (SC-014: 1, 2, and 1 for `never`). The finding has path, element, action, code, reason, the plugin's message and a
hint per code, with `ruleId` `action_failed` or `entry_state_failed`. After each failure: notes released, then the reset,
then the editor closes, and the next segment runs. `editor.closed` by the user: the highlight is named, the reset is
`skipped`. Revalidation: `schema_changed` between two segments; a new host session with another `schemaGeneration`: attempt
1 fails at step 2, stage 2 runs again after a reset, attempt 2 completes with the new generation in its requests; the file
invalid under the new schema ends the run with exit 1. A mismatch without a retry left fails the segment, and the next one
starts with a revalidation.
**Implementation:** plan §3.13: the segment is read from `ctx.compiled` at the start of every attempt, the set of codes, the
one counter, `#findings()`.
**Gate:** ORCH.

---

## G9: End to end [P]

### T080 [P]: The demo files of lane C12

**Files:** new `specs/krate-demo-phase12/evidence/projects/**`; new `tests/unit/lane-projects-phase12.test.ts`. **Needs:**
T062, T066, T040. **Proves:** SC-025 to SC-028 (files).
**Failing test first:** plan §10 "Demo files", every cell of the table, on the compiled timeline: `profundum`, `fixture`,
the copy of each without presentation (equal transitions, MIDI and duration), `abort`, `off` (one good, one refused with
exactly `presentation_unavailable`). The nested page is not showing before its `select_page` by `followView`, the
validator's own model. One marker per view, each after its action and before its end, a highlight's at least 300 ms after
its time. The names in `lane-c12.mjs` equal the files that exist.
**Implementation:** the files and their run configurations: Profundum with `seeds` as lane C10 uses them, the fixture with
an empty list. Large elements are highlighted first (R6). IDs come from the two committed snapshots.
**Gate:** ORCH.

### T081 [P]: The Profundum pack, both snapshots

**Files:** `tests/unit/authoring-pack-profundum.test.ts`. **Needs:** T060, T061. **Proves:** SC-012 (both packs), prepares
SC-013.
**Failing test first:** from the snapshot with a schema: 275 elements in the plugin's order, 0 differences, all 21 examples
exported and valid with 0 / 0 / 0, no host name, user name or drive path in any file, LF only; from the one without:
`elements` `[]`, exactly today's ten examples; `FORMAT.md` and `AUTHORING.md` equal in both. Today's cases on the old
snapshot keep their counts. A count that differs from 275 or 21: read the snapshot, then STOP AND SURFACE.
**Gate:** ORCH.

---

## G10: Integration (sequential, last)

### T090: Both sides once more, the lane register, PENDING-CI

**Files:** new `specs/krate-demo-phase12/evidence/lanes.md`. **Needs:** G9. **Proves:** SC-030 (register), FR-064, FR-065.
1. HOST-REAL once more, only if a file under `host/`, `fixture-plugin/`, `src/host/`, `src/metadata/` or
   `contracts/host-protocol/` changed after T040; else quote T040's lines.
2. `lanes.md`, in the form of `specs/krate-demo-phase11/evidence/lanes.md`: one entry each for B12, C12 and CI with SC ids,
   who runs it, what the user does first, the precondition, the exact command, the record, exit codes and the stop rule
   (plan §10 table; order Phase 11's W11 and U11, then B12, C12, CI; when B11 runs again after B12, B12 runs again before C12). Also the spec's "Not
   needed, and why" list, and the list of plan §7.5 "Cases outside the local gates" with tag or variable.
3. **PENDING-CI**, with the job that proves each: SC-030 `orchestrator-windows` and `native-windows`
   (`.github/workflows/demo-ci.yml`), `build-windows` and `test-windows` (`ci.yml`); SC-009 on the real Profundum:
   `native-windows` (`metadata-profundum.test.ts`). **`demo-ci.yml` needs no edit** (plan §8.3): confirm by reading that
   both jobs still name the files and globs, and quote the lines. A missing line is a STOP, not an edit.

**Gate:** TOOLING lints only.

### T091: Closing checks

**Files:** delete `src/placeholder.ts` and its imports; new `specs/krate-demo-phase12/evidence/records/closing.md`.
**Needs:** T090. **Proves:** SC-023, SC-034 (local), SC-029's empty diffs; FR-066.
Each result quoted by its last line in `closing.md`, commands from the repository root:
1. `grep -rnE "PLACEHOLDER\(|notImplemented" apps/krate-demo/{src,host,fixture-plugin,tests}` prints nothing.
2. `node tools/lint-odr.js`, `lint-serial-test-runs.js`, `lint-test-scope.js`, `lint-tidy-scope.js`,
   `lint-demo-no-ai.js` and `lint-demo-plugin-names.js` (the last two also with `--self-test`), both probe checks with and
   without `--self-test`: exit 0. No plugin lint: no plugin changed.
3. `git diff --name-only <phase base>` with the untracked files: every path is inside rule 1. Empty for `plugins`, `dsp`,
   `cmake`, `extern`, `CMakeLists.txt`, `.github`, `apps/krate-demo/package.json`, both lockfiles,
   `apps/krate-demo/contracts/presentation`, `apps/krate-demo/fixture-plugin/resources` and
   `host/src/{process_loop,schedule,mirror,writer_thread}.*`.
4. `git diff <phase base> -- apps/krate-demo/tests apps/krate-demo/contracts`: every changed assertion of an existing test is
   in plan §7.4 or correction 2; list them with their FR.
5. The clang-tidy tree is configured again once for the new files
   (`"C:/Program Files/CMake/bin/cmake.exe" --preset windows-ninja -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF`),
   and `presentation_bridge.cpp`, `presentation_test.cpp` and `fixture_panel_scroll_test.cpp` are in
   `build/windows-ninja/compile_commands.json`. The closing gate runs
   `./tools/run-clang-tidy.ps1 -Target krate-demo -BuildDir build/windows-ninja -Jobs 4` itself; not run twice.
6. Remove this phase's own folders under `F:/tmp/krate-demo-phase12/`, never anything else under `F:/tmp`.
7. "Deferred to the main loop at close": commit, then B12, C12 with their commands; then the user's CI.

**Gate:** the closing gate: ORCH, NATIVE over both test executables, TOOLING, `lint-odr`, clang-tidy with 0 warnings.
Expected reds: none.

---

## Notes for the comply step

- Every compliance row cites a log line or a `file:line`. **PENDING-LANE** until its record exists for HEAD: SC-006 timed
  case and SC-029 (B12); SC-003 window part, SC-013, SC-019 first and third bullet, SC-021 real plugins, SC-025 to SC-028
  (C12). **PENDING-CI:** SC-030, and SC-009 on the real Profundum.
- The compliance file states add. §14.6 in the words of the spec ("Acceptance lists of the addendum"): items 1, 5 and 10
  are not done here, and `scroll_to` is proved on the fixture only. For item 9 it also cites Phase 11 SC-020.
- It copies the list of cases outside the local gates (plan §7.5), and says of each `[performance]` or hidden case who ran
  it and where the record is.
- The addition of four warning names (PD12), the split into `presentation-tracker.ts` and `presentation-walk.ts`
  (correction 6) and the start value of the example schema's tab are plan or task decisions. They lower no bar.
