# Tasks: Krate Demo Phase 23, Visual Emphasis

**Spec:** `specs/krate-demo-phase23/spec.md` (DS1 to DS12, FR-001 to FR-072, SC-001 to SC-038).
**Plan:** `specs/krate-demo-phase23/plan.md` (0 corrections C1 to C15, 0.1 texts R1 to R8, 0.2 texts for Phase 22, 2.2 order of a take, 3 modules, 4 contracts, 6 safety, 7 tests,
8 build, 10 lanes, 12 PD1 to PD20). Section 0.2 now holds the places on upright and square canvases.
**Roadmap:** `specs/Krate-demo-roadmap.md`, Phase 23.
**Date:** 2026-12-27. **Branch:** `feat/krate-demo`. HEAD at writing: `45789ff08`; amended for the code of Phases 18, 25 and 22 at `678dbb17a` (corrections 11 to 23).
**Status:** DRAFT task list. Nothing is implemented, built or run. **Platform:** Windows only.

**THE APPLICATION CONTAINS NO AI:** no model call, no speech service, no MCP server, no network call. A task that would add one is defective.

---

## How to read this file

- Groups run in order. A group marked **[P]** runs its tasks at the same time. Each of its tasks creates new files, or edits an existing file (or a placeholder of this phase) that is no
  barrel, index, configuration, schema, common test helper or workflow file and that no other task of the group touches. File lists are pairwise disjoint within a [P] group. This is the
  reading of [P] that Phases 12 and 14 to 18 and 22 used.
- **Every edit of a shared file is in a sequential group:** the `CMakeLists.txt` files, the frozen helper headers, the probe headers, contract schemas with their fixtures and tests, `rules.ts`,
  `limits.ts`, `kinds.ts`, `src/*/index.ts`, `src/*/types.ts`, the pinned-list tests and the common test helpers are written in G3, G4 and G10, up front, with a compiling placeholder where a shared
  file needs a module that a later task writes. So G5, G6, G11, G12 and G14 are parallel.
- Each task is the executor's binding instruction. Where it names a section of `plan.md`, a PD or an SC row, **that text binds the task as if copied here**, as amended by
  "Corrections to the plan". Every clause of a row of plan 7.2 that a task proves is an assertion, and so is every bullet of the SC in `spec.md`.
- **Canonical order: failing test → implement → zero warnings → tests pass.** This phase has no probe task, so there is no exemption.
- Paths without a prefix are below `apps/krate-demo/`. `EV/` = `specs/krate-demo-phase23/evidence/`, `HELPER/` = `plugins/shared/src/presentation/helper/`, `FX/` =
  `apps/krate-demo/fixture-plugin/`, `PR/` = `plugins/profundum/`, `SE/` = `plugins/seraphis/`, `TH/` = `tests/test_helpers/`, `<records>` = `EV/records`. In a command the name is written out.
- "The profile" = `node specs/krate-demo-phase17/evidence/test-profile.mjs`, put in front of every run of a test executable.
- **Find code by its name, not by a line number.** The plan's line numbers are of `45789ff08`.

### Preconditions the main loop meets before the build stage

1. `spec.md`, `plan.md` and this file are committed, and the user has seen R6 and R8 (plan 0.1).
2. `git status --porcelain -- apps/krate-demo plugins dsp tests` is empty. Other uncommitted files (at writing: records of Phase 16's lane B16) are listed in `start.md` and stay untouched.
3. `apps/krate-demo/node_modules` exists. `build/krate-demo-probes` exists, or is configured by the command below. FFmpeg 9.1 or newer is installed (G15 and the lanes need it).
4. No two phase workflows run in this working tree at the same time. Phases 22 and 25 are built. Lanes T22 and L22 of Phase 22 use the Profundum bundle of its lane B22: they are done before lane B23 first builds that
   bundle again, or their open trials start anew.

### Dispatch instructions (read before converting this file into groups)

- **`native_targets`:** `krate_presentation_helper`, `krate_demo_host`, `KrateDemoFixture`. **Never the bundle targets `Profundum` or `Seraphis`.**
- **`test_targets`:** `shared_tests`, `profundum_tests`, `seraphis_tests`, `krate_demo_fixture_tests`, `krate_demo_host_tests`. **`plugins_touched`:** `profundum`, `seraphis`.
- **`args.gate_prefix`:** `node specs/krate-demo-phase17/evidence/test-profile.mjs`.
- **`args.build_tree`:** `dir` = `build/krate-demo-probes`; `configure` =
  `"C:/Program Files/CMake/bin/cmake.exe" -S . -B build/krate-demo-probes -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DSMTG_CXX_STANDARD=20 -DVSTWORK_BUILD_TESTS=ON -DVSTWORK_BUILD_KRATE_DEMO_PROBES=ON -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF -DGIT_EXECUTABLE="C:/Program Files/Git/cmd/git.exe"`.
- **`parallel=true`:** G2, G5, G6, G11, G12, G14. **Sequential:** G1, G3, G4, G7, G8, G9, G10, G13, G15, G16.
- **Gate per group:** G1, G8: none (`specs/` and `.gitattributes`). G2, G4, G10 to G14: ORCH. G3: NATIVE. G5, G6, G7, G9, G15: NATIVE and ORCH. G16: the closing gate (all lanes, clang-tidy, `lint-odr.js`).
- **No gate lane reaches files under `specs/`**, nor `contracts/presentation/*.test.mjs`. A task that writes such a file runs lane EVID or lane P on it and quotes the last lines. T172 runs all of them together.
- **Planned stop:** T080 (the lanes of the first half). It only looks at files. **Resume so that the task runs again:** the main loop adds one dated line at the end of the task's section, then
  starts the stage with `resumeFromRunId`, `args.retry_tasks: ["T080"]` and `args.retry_epochs: {"G8": 2}`. `args.unblock` would count the old `blocked` answer as done without looking again.
- Any task also stops (`blocked`) when it needs a frozen signature changed, an assertion dropped, a path outside rule 1, or a ruling that neither spec nor plan holds.

### Rules every task obeys (a task that breaks one is defective)

1. **Scope fence.** Only the paths of the tasks' **Files** lines change. **Never:** `dsp/`; of a plugin its `resources/`, `src/{processor,parameters,preset,update,engine}/`, `MANUAL.md`, `CHANGELOG.md`,
   `version.json`; any other plugin; `host/src/`; the host-protocol, capture and narration contracts; `package.json`, `package-lock.json`, the tsconfig, lint and vitest configurations;
   `tools/`; `.github/`; `.claude/`; any `CLAUDE.md`; any `.uidesc`; an existing baseline; another phase's folder except as T001 says.
2. **Never the user's real setup.** A plugin is loaded from the build tree by explicit path only; the plugin cases use editors compiled into the test programs. No test reads or writes a system VST3 folder, `ProgramData`
   or the user's settings: C++ cases use `TH/scoped_settings_dir.h` through the present `PresentationSession`, and start through the profile. Demo projects lie in a temporary directory (`useTempDir`).
3. **Never a lane of the main loop or the user** ("Lanes" below): no bundle build, pluginval, `tools/gen-screenshots.js`, real editor window, recording, LLM, voice file, CPU lane, CI trigger, nor a measurement longer than
   about five minutes. No agent sets `KRATE_DEMO_PRESENTATION_EDITOR`. The task writes the script, tests its rules on planted records, and returns done with the note "deferred to the main loop at close: run `<script>`".
4. **Hidden and opt-in.** A C++ case that needs the desktop, a recorder or a real bundle has `[.]` and a tag of its own. Such TypeScript cases lie in `tests/host-real/` or `tests/assembly-real/`, off by default.
5. **Test edits.** No assertion is dropped, loosened or skipped, no tolerance widened. A task that removes or changes a line of a test file which exists at the phase base puts the row
   `file | removed lines | reason` into its notes. T170 collects them in `EV/test-edits.md`. (No parallel task writes that file.)
6. **No total is pinned** for what Phases 22 and 25 change too (rules, kinds, catalog members): compare with the code's table. The 23 exceptions of `no-coordinates.test.ts` are the one total that the spec fixes.
7. **Audio thread:** nothing of this phase is reachable from `process()`. **Helper names:** no function called `begin`, `end`, `find`, `start`, `stop`, `open`, `close`, `apply`, `reset`, `process`, `update`, `send` or
   `publish`; the audio-thread lint resolves by name. A lint hit is cured by another name, never by a mark or a baseline line.
8. **VSTGUI only.** No Win32 name in the helper or in plugin code, no native menu, no `ShowWindow`, `SendInput`, `mouse_event` or `keybd_event`. No `editor.uidesc` changes, so there is no XSLT.
9. **ODR.** Before every new class or struct: `grep -rn "class <Name>\|struct <Name>" dsp/ plugins/ tests/ apps/krate-demo`; quote the result. A new test `.cpp` under `plugins/` is wrapped with `node tools/wrap-test-unity.js`.
10. **No place leaves the recording** (FR-033): no area, coordinate or rectangle in a demo file, catalog, snapshot, protocol message, log, finding, event or console line. Only `element-areas.json` and the assembly hold places.
    No name of a real plugin, its parameters or a shipped template in `src/`, `contracts/`, `FORMAT.md` or `AUTHORING.md`; `GUIDE.md` names the shipped template and no plugin (T122). Texts use `example_synth`.
11. **One heavy job at a time.** Build only in sequential tasks and gates:
    `"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target <targets> -- -m:2 /nr:false`. Several cases run only through
    `<the profile> node tools/run-gate.js --bin build/krate-demo-probes/bin/Release --share 4 --filter '<filter>' <exe>`; one case by its name directly. No tool call longer than 270 s: start detached, wait in calls of at most 270 s.
12. **What a [P] task may run.** C++: nothing is built or run; the gate does it. TypeScript, from `apps/krate-demo`: `npx tsc --noEmit -p tsconfig.json` (it judges only errors in its own files),
    `npx eslint --max-warnings 0 <own files>`, `npx vitest run <own tests>`, `node --test <own contract test>`; and EVID on its own scripts. Another task's half-written file is no finding.
13. **Red first.** Each new case runs before its implementation and its red is quoted in the notes. A C++ case of G5 gets its red from the gate of G5 (table below). Where the code is there already, the task shows the
    red with a planted wrong input and says so.
14. **Evidence scripts:** ES modules for Node 24, built-ins only (the application's modules through `loadApp`), nothing runs on import (`import.meta.main`), no stdin, no socket. Each exports its pure functions and
    `main(argv, seams)`. Exit 0 = passed; 1 = a check failed or an answer is open; 2 = usage or a missing precondition, and nothing was written. The last line is `<lane>: PASS <n>/<n> checks` or `<lane>: FAIL <first check>`.
    Before anything heavy each asks `busyMachine()`. Tests: `fs.mkdtempSync`, that folder deleted by its full name.
15. **Private data.** No file holds a user name, a machine name or the path of a voice folder. Voice files are AI-generated: a file says "the voice files" and names no person.
16. **Scratch** is a new folder of the task's own below `F:/tmp/krate-demo-phase23/`, deleted by its full name. Never a wildcard, never a file of someone else. `node tools/clean-test-output.js --apply` never runs.
17. **Zero warnings** in the compiler, clang-tidy, tsc, eslint and vitest. No commit, no push, no CI trigger: the main loop commits; the user opens the one pull request.
18. A **placeholder** throws `new Error('not implemented yet (Tnnn)')` where nothing calls it yet, or keeps today's behaviour where something does; it has its final signature and passes tsc and eslint. None is left after G13.

### Lanes (referenced by every task)

- **ORCH**, from `apps/krate-demo`: `npm run typecheck`, `npm run lint`, `npx vitest run`, `npm run test:contracts`, `npm run check:no-ai`, `npm run check:plugin-names`.
- **P**, run by the task itself from the repository root: `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"`.
- **EVID**, run by the task itself from the repository root: `node --check <script>`, `node --test <its .test.mjs>`; all: `node --test "specs/krate-demo-phase23/evidence/*.test.mjs"`.
- **NATIVE:** capped build of the targets above in `build/krate-demo-probes`; `tools/check-build-warnings.js` on the log; `run-gate.js` through the profile with
  `'~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]'` over the cases that the change reaches (the narrower filter of plan 8.4 for a task's own run); `lint-presentation-api-guard.js`, `lint-plugin-presentation.js`,
  `lint-plugin-editor-baseline.js`, `lint-plugin-state-paths.js`, `lint-audio-thread-allocations.js`, `lint-process-allocation-probe.js`, `lint-odr.js`.
- **FFMPEG**, opt-in, agent-run, alone on the machine: `npm run test:assembly` (T161 only).
- **TOOLING:** nothing of this phase lies in `tools/` or `.github/`; T170 runs the repository lints.
- **Main loop or user only:** B23 first, S23, M23, A23, B23 final, R23, P23, T23, CI. T071 and T171 register them.

### Corrections to the plan made in this list (binding; every assertion of plan section 7 is kept)

1. **Tests of the looks come before the looks.** Plan steps 2 and 3 become: headers, probe and placeholders with today's behaviour (G3), all C++ tests (G5, red), the helper's three modules side by side (G6).
2. **The geometry has a file of its own**, `src/assembly/shot-geometry.ts`: `CanvasShape`, `viewOf`, `restingView`, `progress`, `pictureDuring`, `placeCallout`, `CalloutPlace`. `shots.ts` keeps `layShots` and exports these names again, so every
   import path of plan 3.9 stays right. Two tasks can then work at the same time.
3. **More cases for the same modules, in files of their own,** so that no parallel tasks share one: `measure-steps.test.ts` (T041), `capture-measuring.test.ts` (T042), `engine-base-messages.test.ts` (T012, the message comparison of SC-007; also quoted by `engine-measure`),
   `shots-areas.test.ts` (T133), `status-shots.test.ts` (T151). The cases of `shots-staleness.test.ts` that need several commands come in T160.
4. **More tests pin what this phase changes than plan 7.4 lists.** They belong to the task named: `validator-tables.test.ts` (T101); `engine-api-types.test.ts`, which says "exactly the eight seams" (T033); `presentation_state_test.cpp` of both plugins and every
   other literal `schemaRevision` in their presentation cases (T044, T045); `interfaces.test.ts` and `assembly-scaffold.test.ts`, which pin the compositor's operations and `TEXT_ROLES` (T102); `trace`, `regenerate`, `record` and `workflow-chain.test.ts`, which name the kinds (T032).
5. **Listing `r2` is `r1` with another revision line** (C6). T044 and T045 write it that way; the present case that compares the listing with the schema proves it at the gate.
6. **Fixtures of the phase base:** the message list is written by the test file itself under an environment variable, started by an `EV/` script, because `tests/helpers/engine-run-context.ts` imports vitest and cannot run in plain Node.
7. **`lane-b23.mjs` gets both modes in the first half** (T050). `lane-a23-asan.mjs` comes in the first half too (T053): all case names are known then.
8. **`GUIDE.md` and the presentation documents come in G11,** not in step 14; they need only texts that the plan fixes.
9. **The one line in `plugins/profundum/CLAUDE.md`** about the hidden case (plan 9) is written by the main loop at the close. T171 holds its text. No task edits a `CLAUDE.md`.
10. **One commit for FR-021:** T100 and T101 change schema, `FORMAT.md` and both `walkthrough-emphasis.json` together; the main loop commits G10 and G11 as one, because the rules' checks and fixtures come in T110.

**Corrections 11 to 23 (main loop, 2026-12-27), after a comparison of this list with the code of Phases 18, 25 and 22.** Each also stands in the `Files` line of its task.

11. **Upright and square canvases belong to this phase** (plan 0 and 0.2, R9 to R12). T001 no longer stops when `layout.ts` exists. Every case over "canvas shapes" runs over 1920 × 1080, 1080 × 1920 and 1080 × 1080, with
    1440 × 900, 960 × 600 and 900 × 900 recordings among the sizes.
12. **A changed table reaches full-table tests.** A test file or test helper outside a task's list that must follow only because a table over all commands, kinds, rules, limits, seams or schemas got a new row, or
    because it pins a text that this phase changes on purpose, may be edited by the task or by the gate's fixer. The assertion stays as strict as before, and the edit gets its row for `EV/test-edits.md`. Two parallel tasks that
    need the same file leave it to the gate's fixer.
13. **Stored reports hold the limits.** Every report prints all `LIMITS`, so five new ones change every stored report. `reports-before.test.ts` (Phase 25) and `demo-versions.test.ts` (T011) put exactly the five new members into the
    stored text and then compare for equality, as `RAISED_LIMITS` in the first file does for two numbers. The stored files do not change. Wherever this list says that the reports of the base stay "unchanged", it means: but for these five members.
14. **`reports-before.test.ts` leaves out one file by its name:** `rules/schema_version_unsupported/reject.json`, because T100 has to change that demo file from version 2 to 3.
15. **`render-configuration.schema.json` gets one member.** `assembly-default-unchanged.test.ts` (Phase 22, SC-036) compares it byte for byte. The case becomes: today's schema without `template` has the stored bytes when both are
    written with `JSON.stringify`. T001 adds one sentence to P22 FR-064 and SC-036. The six stored projects of that fixture stay equal byte for byte.
16. **`TEXT_ROLES` is in `src/assembly/layout.ts`,** beside `UPRIGHT_ROLES`; both get `comparison_label` with size 32, 24 characters and 1 line.
17. **`requireInputs` and `ffmpeg` are in `src/assembly/work-folder.ts`,** shared with the thumbnail. `requireInputs` refuses a file outside the project; the logo lies in the application's `branding/`, so it is checked by a function of its own.
18. **A published video depends on the shots too.** The four `published-*` kinds have their own inputs, `PUBLISHED_INPUTS`; they get the same two conditional inputs as `assembly-config`. `publishing.ts` compares settings with
    `changedSettings` as well, so a changed template makes a published video stale.
19. **`export --preset` is a path of its own** (`src/cli/export-preset.ts`); both ways refuse through `refuseExport` in `assembly-inputs.ts`. The missing-area line goes there. The thumbnail shows no shot and no template (R12).
20. **Evidence scripts of Phases 16 and 18 walk over all kinds:** `specs/krate-demo-phase16/evidence/{acceptance-checks.mjs,planted-project.test.mjs}`, `specs/krate-demo-phase18/evidence/lane-h18.mjs`. They are named exceptions to rule 1: T032 lets
    them skip a kind with `optional` that has no entry, T103 lets `missingInputs` skip an input with `when`. Their other checks stay. The tests `acceptance-checks`, `acceptance`, `planted-project` (Phase 16) and `lane-h18` (Phase 18) are run by both tasks.
21. **The fixture plugin's revision** is `kFixtureSchemaRevision` in `FX/src/fixture_ids.h`, today 3; it becomes 4. The committed snapshot `tests/fixtures/demo-files/fixture-reference/plugin-metadata.json` follows in T091 (revision and styles).
22. **Numbers of today** (`678dbb17a`): 63 rules (68 after this phase), 16 artifact kinds (17), 40 limits (45), 5 compositor operations (6: `warnings`), 8 engine seams (10). `placePicture` and `TEXT_ROLES` are in `layout.ts`. Compare with
    the table where rule 6 asks for it.
23. **Timeouts under load:** a case whose only failure is a timeout is run again alone, its whole file, once. When it passes, it is reported as load and counted green. No limit is raised, and the user's own processes are never stopped.
24. **The Seraphis snapshot already follows the first half (2026-12-28, CI of PR 353).** Its `highlightStyles` and `schemaRevision` are those of today's plugin, all looks included, because `native-windows` compares it with the real plugin. T091 replaces the list
    by the final one, as planned. `metadata-seraphis.test.ts` compares the version with `version.json`, and `reports-before.test.ts` leaves out the schema revision against the committed snapshots.

### Expected reds, by gate

| After | Red and expected | Anything else red |
|---|---|---|
| G1 to G4 | none | a defect |
| G5 | `Shared_PresentationHighlightStyles`, `Shared_PresentationHighlightViews`, `Shared_PresentationHighlightState` (T046); `<Plugin>_HighlightLook`, `_HighlightMeasureStyles`, `_HighlightLookSeveral`, `_HighlightLookPartialRedraw`, `_HighlightLookCleanEnd`, and the present cases whose declared list is now seven names (T044, T045); `engine-measure`, `measuring-no-place`, `engine-measure-failures`, `engine-needed-areas.test.ts` (T047, T048) | a defect |
| G6 to G9 | none | a defect |
| G10 | `validator-rules.test.ts` and `report-text.test.ts`: the five new rules have no fixture folder and no pinned text yet (T110). `authoring-doc.test.ts`: only cases that ask for a member or rule that T112 writes | a defect |
| G11 to G16 | none | a defect |

A case is red **by an assertion**, never as a crash, a hang, a build error or a load error.

### Dependency overview

```
FIRST HALF
G1      T001 spec texts, amended rows, phase base, .gitattributes
G2 [P]  T010 assemblies of the base · T011 reports of the base · T012 messages of the base        (unchanged code)
G3      T020 CMake lists, frozen headers, placeholders → T021 probe headers
G4      T030 shot types, area contract → T031 execution schemas → T032 the kind element-areas → T033 seams, fakes → T034 lane-common
G5 [P]  T040 area.ts · T041 measure.ts · T042 capture · T043 fixture, host double · T044 Profundum · T045 Seraphis · T046 shared cases (red)
        T047, T048 engine cases (red) · T049 real-host cases · T050 lane B23 · T051 lane S23 · T052 lane M23 · T053 lane A23
G6 [P]  T060 styles · T061 views · T062 state, editor, provider · T063 the engine measures
G7      T070 real host, warnings, tidy → T071 lanes.md, first version
G8      T080 look for the lanes' results                                      (planned stop)
        --- main loop: commit; B23 first → S23 (user) → M23; commit; resume ---
SECOND HALF
G9      T090 the chosen look → T091 metadata fixtures, style texts
G10     T100 demo file v2 → T101 rules, limits → T102 assembly contracts, types → T103 project rows → T104 test helpers
G11 [P] T110 shot rules · T111 hidden styles · T112 AUTHORING · T113 no coordinates · T114 geometry · T115 strip pictures · T116 FFmpeg input
        T117 template · T118 conditional inputs · T119 lane R23 · T120 lane P23 · T121 trial · T122 GUIDE · T123 presentation texts
G12 [P] T130 layShots (T110, T114) · T131 report text (T110) · T132 compile (T110) · T133 areas.ts (T110) · T134 text.ts · T135 graph.ts · T136 render.ts (T115, T116)
G13     T140 build.ts, compositor (T117, T130)
G14 [P] T150 export, preview · T151 status · T152 resume · T153 zoom · T154 callout, comparison · T155 strip, cards · T156 holds, sound   (T153 to T156 written, not run)
G15     T160 staleness over all commands → T161 npm run test:assembly → T162 warnings, tidy, final
G16     T170 test-edit audit, lints → T171 lanes.md, PENDING-CI → T172 closing checks
        --- main loop: commit; A23, B23 final → R23 (user) → P23 → T23 (user) → CI (user) ---
```

### SC → task map

| SC | Test or red case | Implemented by | Proven by |
|---|---|---|---|
| SC-001 | T011, T100 | T100, T151 | ORCH |
| SC-002 | T100 | T100 | ORCH |
| SC-003 | T110, T131 | T101, T110, T131 | ORCH |
| SC-004 | T111 | T111 | ORCH |
| SC-005 | T047, T113 | T063, T113 | ORCH |
| SC-006 | T040 | T040 | ORCH |
| SC-007 | T012, T041, T042, T047, T048 | T041, T042, T063, T132 | ORCH |
| SC-008 | T048 | T063 | ORCH |
| SC-009 | T118, T133, T150 to T152, T160 | the same | ORCH |
| SC-010 | T010 | every task after G2 | ORCH |
| SC-011 | T114, T130 | T114, T130 | ORCH |
| SC-012 | T114, T130 | T114, T130 | ORCH |
| SC-013 | T130 | T115, T130 | ORCH |
| SC-014, SC-035 | T140 | T130, T140 | ORCH |
| SC-015 | T102, T117 | T102, T117 | ORCH |
| SC-016 | T100, T101, T112, T122, T123 | the same | ORCH, P |
| SC-017 | present checks; T050 to T053, T119 to T121 | the same | ORCH, EVID |
| SC-018, SC-021, SC-022 | T044, T045, T046 | T060 to T062, T090 | NATIVE; names: T091 (EVID) |
| SC-019 | T021, T043 | T021, T043 to T045, T062 | NATIVE |
| SC-020 | T043 to T045 | T043, T061, T062 | NATIVE |
| SC-023, SC-032 | T050 (rules) | T060 to T062, T090 | lane B23 final |
| SC-024 | T153 to T155 | T134 to T136, T140 | FFMPEG (T161) |
| SC-025 | T153 | T114, T135 | FFMPEG |
| SC-026, SC-027 | T156 | T130, T135 | FFMPEG |
| SC-028 | T153 to T155: preview, upright, square | the same, T114, T130 | FFMPEG |
| SC-029 | T051, T119 (rules) | T060 to T062 | lanes S23, R23 |
| SC-030 | T119 (rules) | all | lane R23 |
| SC-031 | T120 (rules) | T135, T136 | lanes P23, R23 |
| SC-033 | T121 (rules) | T100, T112, T122 | lane T23 |
| SC-034 | none possible | none | PENDING-CI |
| SC-036 | T070, T162 | every C++ task | NATIVE, T070, T162 |
| SC-037 | T049, T052 (rules) | T041, T063 | lane M23 |
| SC-038 | T053 (rules) | T060 to T062 | lane A23 |

**FR → task.** FR-001, FR-003 to FR-006: T060 to T062. FR-002: T051, T090. FR-007: T062. FR-008: T061. FR-009: T021. FR-010: T043 to T045. FR-011, FR-065: T070, T162, T050. FR-012: T112. FR-013 to FR-015, FR-021, FR-022: T100, T101. FR-016: T130.
FR-017, FR-018, FR-051: T110. FR-019: T111. FR-020: T131. FR-023: T113. FR-024: T110, T132. FR-025: T042, T063. FR-026 to FR-030: T040, T041, T063. FR-031, FR-060: T133, T150. FR-032: T118, T160. FR-033: T047, T123. FR-034 to FR-038, FR-071: T114, T130, T135.
FR-039 to FR-043: T114, T130, T134. FR-044 to FR-047, FR-070: T115, T130, T136. FR-048 to FR-050: T130, T134, T135. FR-052 to FR-054: T117, T140. FR-055: T117, T140, T155. FR-056, FR-057: T140. FR-058: T010, T118. FR-059, FR-072: T130, T140. FR-061: T122.
FR-062: T123. FR-063: every script's task. FR-064: rule 1, T172. FR-066, FR-068, FR-069: T001. FR-067: T152.

---

# First half

## G1 — Start (sequential)

### T001 — Spec texts, amended rows, phase base, line ends

**Files:** `specs/krate-demo-phase23/spec.md`; `specs/krate-demo-phase22/{spec,tasks}.md`; `specs/Krate-demo-roadmap.md`; `specs/krate-demo-phase10/spec.md`; `specs/krate-demo-phase15/spec.md`; `.gitattributes`; new `EV/amended-rows.test.mjs`,
`EV/records/start.md`. **Proves:** FR-066, FR-068, FR-069. **Text:** plan 0.1, 0.2, 7.1 (`.gitattributes`), 8.5 step 0.

**Test first.** `amended-rows.test.mjs`, red on today's documents:
- "each amended row names Phase 23": the roadmap's two lines about highlights by the compositor, P10 FR-055, P15 FR-023, FR-029 and FR-066, P22 FR-058, FR-059, FR-064 and SC-036 (found by their number or their words, not by line);
- "the spec has R1 to R12": the new sentence of each of the twelve texts stands in the row it names;
- "the case of FR-066": `start.md` says that `src/assembly/layout.ts` and `publishing/` were there;
- "a planted row without the name is reported", on a text in memory.

`presentation-api.md` is not checked here; T123 changes it.

**Implement.**
1. `git status --porcelain -- apps/krate-demo plugins dsp tests` is empty, else `blocked` with the names.
2. `start.md`: exactly one line `## Phase base: <40 hex>` with `git rev-parse HEAD`; whether `src/assembly/layout.ts` and `publishing/` exist (FR-066); the values of `KRATE_PRESENTATION_API`, `VSTWORK_COPY_TO_VST3_FOLDER` and `VSTWORK_INSTALL_PRESETS` in the `CMakeCache.txt` of `build/krate-demo-probes`,
   `build-asan` and `build/windows-ninja` (or "absent"); the changed and untracked files by name, which are not this phase's work.
3. R1 to R12 go into the rows of `spec.md` in the plan's words. No bar and no limit changes.
4. Each amended row of the other documents gets **one** sentence that names this phase and the FR (for example "Changed by Phase 23 FR-067: …"). No row is rewritten.
5. `layout.ts` exists, so nothing moves to P22 (correction 11). P22's `tasks.md` is not edited; its `spec.md` gets only the sentences of point 4.
6. `.gitattributes`, with a comment that names this phase: `apps/krate-demo/tests/fixtures/assembly/phase23-base/** text eol=lf`, `apps/krate-demo/tests/fixtures/engine/** text eol=lf`, `apps/krate-demo/branding/** text eol=lf`, `apps/krate-demo/branding/**/*.png binary`.

**Verify:** `git check-attr eol text -- <one path of each line>`; EVID. **Gate:** none.

---

## G2 — Fixtures of the phase base [P]

All three run **unchanged** application code. Each writer reads the phase base from `EV/records/start.md` and exits 2 when `git diff --quiet <phase base> -- apps/krate-demo/src` is not clean. No later task writes these fixtures again. **Text:** plan 7.1.

### T010 — [P] Assemblies, subtitles, manifests and FFmpeg texts

**Files:** new `EV/write-base-assemblies.mjs`, `tests/fixtures/assembly/phase23-base/**`, `tests/unit/assembly-unchanged.test.ts`. **Proves:** SC-010, FR-058.

**Test first.** `assembly-unchanged.test.ts`, red while the folder is missing. For each of the four projects of `tests/helpers/assembly-project.ts` (one segment; three segments with voices and holds; a file with shots as notes; all settings changed), for export and preview, byte for byte: the assembly, the SRT, the manifest,
the filter graph, the ASS and the chapter text. For the second project also `export --preset` with `instagram-reels` and with `square-post`: the same texts and the thumbnail's plan (pattern: `tests/fixtures/assembly/default-export/projects.ts`). "A planted difference": one changed byte in a copy in memory is reported with file and line.

**Implement.** The script builds the four projects in a temporary folder and writes the texts. Hashes of generated sound files are replaced by one word; the same replacement is a function that the test uses. The project definitions live in one new module below the fixture's folder or in the script and are imported by both, so they cannot differ.

**Gate:** ORCH; EVID (`node --check`).

### T011 — [P] Validation reports

**Files:** new `EV/write-base-reports.mjs`, `tests/fixtures/demo-files/phase23-base-reports/**`, `tests/unit/demo-versions.test.ts`. **Proves:** SC-001 (first case), FR-022.

**Test first.** `demo-versions.test.ts`, red while the folder is missing: "every example and trial has the report of the phase base": report JSON and report text of every demo file under `authoring/examples/` and of `rounds/1/demo.json` of the accepted trials
`specs/krate-demo/trials/2026-12-18-profundum-phase8-1`, `2026-12-25-profundum-phase16-1` and `2026-12-27-seraphis-phase16-1`, each validated with the snapshot that its present test or its own record uses. "Every source has rows", with the list of files taken from the disk at the phase base (`git ls-tree`). "A planted difference" is reported.

**Implement.** The script writes one file pair per demo file and prints how many. Members of a report that differ from run to run are replaced by one word each. T100 adds the further cases of SC-001 to this test file.

**Gate:** ORCH; EVID (`node --check`).

### T012 — [P] Messages of the engine

**Files:** new `EV/write-base-messages.mjs`, `tests/fixtures/engine/phase23-base-messages.json`, `tests/unit/engine-base-messages.test.ts`. **Proves:** SC-007 ("messages without an area shot").

**Test first.** `engine-base-messages.test.ts`, red while the fixture is missing: a run of Profundum's `walkthrough-presentation.json` on the fake engine host; every message with method and parameters, in order, equals the fixture. The words that differ from run to run (attempt and take IDs, folders, times) are replaced by one word
each. "It has layout actions and highlights" (non-vacuity). "A planted swap of two messages is reported."

**Implement.** With `KRATE_DEMO_WRITE_BASE_MESSAGES=<file>` the same case writes the list and then compares it; without the variable it only compares. No case is skipped in either way. The script checks the unchanged `src/`, sets the variable and starts `npx vitest run tests/unit/engine-base-messages.test.ts`.

**Gate:** ORCH; EVID (`node --check`).

---

## G3 — C++ shared surface (sequential)

### T020 — Source lists, frozen headers, placeholders with today's behaviour

**Files:** `plugins/shared/CMakeLists.txt`, `plugins/shared/tests/CMakeLists.txt`, `PR/tests/CMakeLists.txt`, `SE/tests/CMakeLists.txt`, `FX/tests/CMakeLists.txt`; new `HELPER/presentation_highlight_styles.{h,cpp}`; `HELPER/presentation_{overlays,view_state,editor,provider,operations}.{h,cpp}`,
`HELPER/presentation_element_table.cpp`; new, almost empty: `plugins/shared/tests/test_presentation_helper_styles.cpp`, `{PR,SE}/tests/unit/presentation/presentation_highlight_look_test.cpp`, `PR/tests/unit/presentation/presentation_reference_rects_test.cpp`,
`FX/tests/{fixture_render_support.h,fixture_render_support.cpp,fixture_measure_styles_test.cpp}`; the present callers that must compile again: `plugins/shared/tests/test_presentation_helper{,_bindings,_panels}.cpp`, `presentation_helper_editor.{h,cpp}`. **Text:** plan 3.1, 3.2, 8.2.

This task changes types, not behaviour. The proof is that every present case stays green.

1. `presentation_highlight_styles.h` exactly as plan 3.1. The placeholder `.cpp` has one row, `demo_focus` with `HighlightLook::Frame`; `highlightDrawingAt` gives a 2-unit frame at every time; `highlightReach` is 0.
2. `presentation_overlays.h`: `PresentationHighlightView` with the constructor `(elementRect, look, clock)` and the members of plan 3.2, `PresentationShadeView` declared. In the `.cpp` the highlight view draws as today; `refreshMovement()` returns false; the shade view draws nothing.
3. `presentation_view_state.h`: `HighlightEntry`; `highlights` becomes `std::vector<HighlightEntry>`; the reported style is the entry's name. `presentation_editor.h`: `setHighlight(std::size_t, HighlightEntry)`, `overlayRedraws()` (returns 0). The provider passes index 0; the constant `kHighlightStyle` goes away and
   the table reads `highlightStyles()`. The clock is the one that the helper uses today for durations, with the test seam in front.
4. All new source files stand in the enumerated lists. No helper file names `KRATE_PRESENTATION_API`. No new target, option or executable; the clang-tidy target `krate-demo` exists already.
5. These headers are **frozen** after this task. T061 and T062 may add private members to the headers of their own modules.

**Verify:** capped build of the seven targets of plan 8.4, 0 warnings; `run-gate.js` with the filter of plan 8.4: all green, and the number of cases equals that of the run before the change. **Gate:** NATIVE.

### T021 — The probe judges every style; the shared body of the look cases

**Files:** `TH/presentation_conformance_highlight.h`, `TH/presentation_conformance_run.h` (only the comment of the hook `drawnHighlights`, or a check's name in `kConformanceChecks` when the present list needs it); new `TH/presentation_highlight_look_probe.h`. **Proves:** FR-009, SC-019. **Text:** plan 3.3, C12.

**Test first.** The probe's own list case (`KrateDemoFixture_ConformanceNegatives_CoverEveryCheck`) must still find every check covered: `highlight.style` and `highlight.rect` are the present names, so no new name is needed. If one is, T043 gets its negative.

**Implement.**
- `checkEveryStyle(run, target)`: for each declared style: highlight the target, read the reported style (`highlight.style`), then `expectDrawnAtEveryScale` (`highlight.rect`). `checkReplacement` stays. `kDesignTolerance`, `kWindowTolerance` and `kScaleSteps` do not change. The comment of `drawnHighlights` says that it gives the **element's** rectangle of a look
  that draws more.
- `presentation_highlight_look_probe.h`: the shared bodies of SC-018, SC-020, SC-021 and the redraw of a part, one function each, over hooks: render the frame, render a part onto the same bitmap, set the clock, tick, highlight with a style, clear, the element's rectangle, the number of overlay views, `overlayRedraws()`. Every number of the spec's table of SC-018 and its
  four bullets, of SC-020, SC-021 and of plan 7.2's row "redraw of a part" (30 × 20 units; on the shade only, across an element's edge, at zoom 125 %; 2 code values) stands here once. The list of looks to judge is an argument, so T090 changes one line per plugin.
- It includes no plugin header and no VSTGUI platform header. It is included by no `.cpp` yet; `FX/tests/fixture_measure_styles_test.cpp` includes it so that it compiles.

**Verify:** build; conformance cases of fixture, Profundum and Seraphis green. **Gate:** NATIVE.

---

## G4 — TypeScript shared surface of the measuring (sequential)

### T030 — Shot types for the engine, the contract of the areas

**Files:** new `src/validator/semantic-shots.ts`, `src/capture/area.ts`, `src/assembly/areas.ts`, `contracts/assembly/element-areas.schema.json`, `contracts/assembly/fixtures/{valid,invalid}/element-areas-*.json`, `tests/unit/shots-layout-action.test.ts`; `src/validator/presentation-state.ts` (`EXPANSION_ACTIONS` exported),
`src/assembly/schemas.ts`, `contracts/assembly/assembly-contract.test.mjs`, `tests/unit/assembly-schemas.test.ts`. **Text:** plan 3.4 (first list item), 3.8, 4.2.

**Test first.** `shots-layout-action.test.ts`: `isLayoutAction` is true for every action of the spec's term "Layout action" (one row each), for `open` and `close` on a panel, false for them on a popup and without an index; the same answer for a file's action and for `{ type, ...presentation }` of a `LiveAction`; false for `highlight`, `clear_highlight`,
a note and a parameter action. Contract cases: a valid document with one and with 16 areas, `afterAction` null and 0; refused: 0 areas, 17 areas, a width of 7, a missing member, an extra member at each level, `schemaVersion` 2.

**Implement.** `NeededArea`, `SegmentArea`, `isLayoutAction` in `semantic-shots.ts`; `ElementAreas` in `areas.ts` (type only, built on `NeededArea & Area`, with `Area` imported as a type from `src/capture/area.ts`, so that file is created here with the types of plan 3.5 and a throwing `findArea` for T040); the schema with its loader and
problem function beside the present ones.

**Gate:** ORCH.

### T031 — Execution log and run records

**Files:** `contracts/execution/{execution-log,run-record,run-event}.schema.json` with fixtures, `contracts/execution/execution-contract.test.mjs`, the TypeScript types of these documents (`src/engine/execution-log.ts`, `src/engine/jobs.ts`, `src/engine/categories.ts`), `tests/unit/{engine-schemas,engine-categories}.test.ts`.
**Text:** plan 4 table, C2, R2.

**Test first.** Valid: a log with `measuring` (`fixedMs`, areas with `elementId`, `afterAction`, `ms`) and one without; the reason `element_not_measured` under `capture_failed` in the log and in the run record; `element-areas` in `forgotten[].kind` of record and event. Invalid: a place (`x`, `y`, `width`, `height`) or an extra member inside `measuring`,
the new reason under another category, an unknown forgotten kind.

**Implement.** `element_not_measured` in both copies of `categoryReason`, with the class `retried`; the closed optional member `measuring`; the fourth name in both lists and in `ForgottenKind`. All versions stay 1. Old fixtures stay valid unchanged.

**Gate:** ORCH.

### T032 — The kind `element-areas`

**Files:** `src/project/kinds.ts`, `src/project/status.ts` (or the module that prints `not-recorded`), `contracts/project/project.schema.json` with fixtures and test, `src/engine/run.ts` (`FORGOTTEN_KINDS`, `forgetOrphans` only); `tests/unit/{rules-table,manifest,not-recorded,engine-modes,engine-jobs,trace,regenerate,record,workflow-chain}.test.ts` where they
name the kinds; `tests/helpers/fixture-project.ts` (its table of paths has one entry per kind); the evidence scripts of correction 20. **Text:** plan 3.7 first bullet, 3.6 (`run.ts`), PD6.

**Test first.**
- `rules-table.test.ts`: the new row: keyed by demo segment, path `execution/segments/<key>/element-areas.json`, `REPLAY_INPUTS`, `replay: true`, `optional: true`, after `plugin-audio`.
- `not-recorded.test.ts`: a project without it gets no `not-recorded` line for it, and still one for each of the other three.
- `engine-modes.test.ts`: a segment that is removed from the file forgets four kinds when it had areas and three when it had none; the run record and the event list them. `REPLAY_KINDS` has three members in every place that asks for "all current".
- `assembly-unchanged.test.ts` stays green: a manifest without areas has the bytes of the base.

**Implement.** The row, `optional`, `kind`, `keyedKind` and `replayKind` in the schema, `FORGOTTEN_KINDS` beside `REPLAY_KINDS`.

**Gate:** ORCH.

### T033 — Seams, module signatures and the fakes

**Files:** `src/capture/types.ts` (`TakeContent.measuring?`), `src/engine/index.ts` (`frameSource`, `neededAreas` with their defaults), `src/engine/compile.ts` (the optional member of the type `CompiledSegment` only), new `src/engine/measure.ts` (types of plan 3.6, throwing functions); `tests/helpers/{fake-presentation,scripted-capture,engine-run-context,fake-engine-host}.ts`;
`tests/unit/{engine-api-types,fake-presentation,capture-fakes,engine-helpers,source-scan}.test.ts`. **Text:** plan 3.6, 7.1, PD19.

**Test first.**
- `engine-api-types.test.ts`: `EngineDeps` has exactly the eight seams of today plus `frameSource` and `neededAreas`; the default of the latter is `seg.neededAreas ?? []`.
- `source-scan.test.ts`: "no file under `src/cli/` names the seam `neededAreas`", shown to fail on a planted line in memory. The present rule that only `presentation.ts` and `run.ts` call the host's presentation API stays as it is.
- Fakes: a fake element rectangle appears filled in the frames of the fake `FrameSource` while `measure_dark` or `measure_light` is on, and not otherwise; each planned fault works (refuse a highlight, smear the edge, a second spot, one picture only); `scripted-capture` records `measuring` and writes it nowhere.

**Implement.** Signatures and fakes. Nothing calls `measure.ts` yet; `engine-base-messages.test.ts` stays green.

**Gate:** ORCH.

### T034 — `lane-common.mjs`

**Files:** new `EV/lane-common.mjs`, `EV/lane-common.test.mjs`. **Text:** plan 10, first two paragraphs.

**Test first.** Its own `RECORDS_DIR`, `SCRATCH_DIR` = `F:/tmp/krate-demo-phase23` and `TREE` = `build/krate-demo-probes`; `phaseBase()` reads exactly one heading of `start.md` and refuses none or two; `installSwitches` refuses a cache text in which one of the two switches is ON or missing; the child runner passes on an exit code, redacts the user's folders in the log and kills a
child after its guard time (a real short Node child); `requireSameBinaries(record)` refuses when a hash of host or plugin differs from the record of B23; `seedProject` copies `specs/krate-demo-phase16/evidence/projects/profundum/run-configuration.json` and can set `zoomSeed`.

**Implement.** Names taken from Phase 16's file: `busyMachine`, `requireTool`, `sha256File`, `writeJson`, `headCommit`, `listing`, `compareListings`, `checkInstallsOff`, `bundleOf`, `loadApp`, `checkList`, `readVersioned`, `redactor`. One of them that lies in another phase's file is imported from there; none is copied.

**Gate:** EVID.

---

## G5 — Measuring modules, plugins, tests and the lanes of the first half [P]

Fourteen tasks without a common file. C++ is written here and built by the gate.

### T040 — [P] Finding an area

**Files:** `src/capture/area.ts`; new `tests/unit/capture-area.test.ts`. **Proves:** SC-006, FR-027. **Text:** plan 3.5; spec SC-006.

**Test first.** Generated luma pairs of 960 × 600, 1200 × 750 and 1920 × 1200 with noise of ± 4 from a seeded generator: for the 20 rectangles of SC-006 the result equals the rectangle exactly. Refusals by their word: `no_filled_rectangle` (no pixel, or one picture only), `not_filled` (below 98 %, and a second changed spot far away), `too_small`,
`wrong_size` (a buffer that does not fit `size`). Pixels of value 40 and 215 count, 41 and 214 do not. No refusal text holds a digit.

**Implement.** Pure, one pass. **Gate:** ORCH.

### T041 — [P] The measuring's steps

**Files:** `src/engine/measure.ts`; new `tests/unit/measure-steps.test.ts`. **Proves:** FR-026, FR-028, FR-030. **Text:** plan 2.2, 3.6 (`measure.ts`), 4.3.

**Test first,** over a `MeasureIo` built on the fake presentation:
- nothing is sent before `afterSample`; the operations are reset, entry page and panels, the layout actions in order, and for each area `measure_dark`, `measure_light`, clear, each followed to its end; the areas of one state come right after that state's action;
- `darkSample` and `lightSample` are the sixth of eight frames of their stretch at 30 and 60 frames per second;
- `log` holds the times and no place; `range` runs from the first operation to the last clearing;
- `checkStop` is asked in every step, and its throw leaves the function at once;
- `areaFailure`: the path `/shots/<i>` of the area's first shot, a message that names the element and all shots ("shots 2 and 4: …"); without a shot `/segments/<n>`; a refusal keeps the contract's error and gives `action_failed`; an unusable picture `capture_failed`, `element_not_measured`;
- a failed fixed part gives the finding of the first area not measured yet;
- `readAreas`: only the wanted frames are kept, the source is read once, a missing frame and each fault of the fake give the area and its word.

**Implement.** The host is reached only through functions of `src/engine/presentation.ts`. **Gate:** ORCH (green with T040).

### T042 — [P] The take leaves room for the measuring

**Files:** `src/capture/controller.ts`, `src/capture/verify.ts`; new `tests/unit/capture-measuring.test.ts`. **Proves:** SC-007 (slate, uniform frames), FR-025. **Text:** plan 3.6 (`TakeContent`), C10, R3.

**Test first.** The closing slate comes at least `settleMs` after the range's end, also with `slateLeadMs` 100 and `settleMs` 700; without a range its time is the one of today; `finish` refuses a range that starts before `contentEndSample`; uniform frames inside the range (100 ms added at its end) do not fail the take, one uniform frame in the content does with
`content_uniform`; the capture record has no new member.

**Implement.** `max(contentEnd + settle, measuring end + settle, loop + slateLead)`; the same range in `verifySource`. **Gate:** ORCH.

### T043 — [P] The fixture plugin, its negatives and the host's test double

**Files:** `FX/src/fixture_overlays.{h,cpp}`, `FX/src/fixture_provider.cpp`, `FX/src/fixture_ids.h` (one number); `FX/tests/{fixture_render_support.h,fixture_render_support.cpp,fixture_measure_styles_test.cpp,fixture_schema_test.cpp,fixture_conformance_support.h,fixture_conformance_support.cpp,fixture_conformance_negatives_behaviour_test.cpp}`;
`apps/krate-demo/host/tests/test_double_plugin.cpp` and the files of `host/tests/` that pin its style list. **Proves:** SC-019 (negatives), SC-020 (fixture). **Text:** plan 3.3.

**Test first.** `KrateDemoFixture_MeasureStyles`, tags `[krate-demo][fixture][highlight-look]`: at the fixture's one scale at least 98 % of the element's pixels cross both limits of FR-027 and 0 outside. Two rows more in `KrateDemoFixture_ConformanceNegatives_Behaviour`: a second style reported as the first (exactly `highlight.style`), a second style drawn on the
neighbour (exactly `highlight.rect`). `fixture_schema_test.cpp`: three styles, `kFixtureSchemaRevision` one higher.

**Implement.** `FixtureHighlightOverlay` fills its rectangle black or white through a clip that is only narrowed (`VSTGUI::ConcatClip`); the three styles are declared and accepted; the capabilities and the schema of the test double declare the same three. `fixture_render_support` draws the frame off screen with `VSTGUI::renderBitmapOffscreen`.

**Gate:** NATIVE.

### T044 — [P] Profundum: revision, oracle and the look cases

**Files:** `PR/src/controller/presentation_schema.cpp` (one number); `FX/tests/fixture_bundle_test.cpp` (its hidden Profundum case asks for revision 1, now 2); new `PR/tests/data/presentation-schema.r2.txt`; `PR/tests/unit/presentation/{presentation_oracle.h,presentation_oracle.cpp,presentation_highlight_look_test.cpp,presentation_reference_rects_test.cpp,presentation_highlight_test.cpp,presentation_errors_test.cpp,presentation_schema_test.cpp,presentation_state_test.cpp,presentation_conformance_test.cpp,presentation_tooltip_test.cpp}`.
**Proves:** SC-018, SC-020 to SC-022, the redraw of a part. **Text:** plan 3.3, 7.2 rows 018 to 022 and "Tags", 7.4; spec SC-018 to SC-022.

**Test first.** `presentation_highlight_look_test.cpp`, tags `[profundum][presentation][highlight-look]`, each over the shared body of T021 with three elements and all four looks by name:
- `Profundum_HighlightLook`, `Profundum_HighlightMeasureStyles` (every step of `kScaleSteps`), `Profundum_HighlightLookSeveral` (side by side, one inside the other; shade once; open menu and tooltip equal with and without; a changed style reported and drawn), `Profundum_HighlightLookPartialRedraw`;
- `Profundum_HighlightLookCleanEnd`, also `[lifecycle]`: clear and reset at 100 ms leave 0 views of either class, `overlayRedraws()` is unchanged over ten ticks, `tickCount` stops after the close, state bytes and all parameters are equal.

`presentation_reference_rects_test.cpp`: `Profundum_ReferenceRects`, tags `[profundum][presentation][.][reference-rects]`: without `KRATE_DEMO_REFERENCE_RECTS_DIR` it fails with one line and writes nothing; with it, it writes `reference-rects.json`: the editor's size and each bound element's rectangle in design units from the live views, the tabs above it selected first.

**Implement.** `schemaRevision` 2; `r2` is `r1` with that line; `r1` is untouched. The declared list in the pinned cases is all seven names. `overlayRects` and the hook `drawnHighlights` return `elementRect()`; `readViews` reports the live view's style; `renderFrame` gets the optional rectangle of plan 3.3 (whole frame, then once more onto the same bitmap with every child's
clip bounded). The list of view classes gets `PresentationShadeView`. No case reads more than 15 s; a longer one is split by look.

**Gate:** NATIVE (reds: the table).

### T045 — [P] Seraphis: the same

**Files:** `SE/src/controller/presentation_schema.cpp`; new `SE/tests/data/presentation-schema.r2.txt`; `SE/tests/unit/presentation/{presentation_oracle.h,presentation_oracle.cpp,presentation_highlight_look_test.cpp,presentation_highlight_test.cpp,presentation_errors_test.cpp,presentation_schema_test.cpp,presentation_state_test.cpp,presentation_conformance_test.cpp,presentation_tooltip_test.cpp,presentation_popup_test.cpp}`.
**Proves, text:** as T044.

The five cases `Seraphis_HighlightLook`, `_HighlightMeasureStyles`, `_HighlightLookSeveral`, `_HighlightLookPartialRedraw`, `_HighlightLookCleanEnd`, tags `[seraphis][presentation][highlight-look]`, the last also `[lifecycle]`, with the same assertions as T044 on three elements of Seraphis. "Above" also covers the preset browser, which stays over the highlights.
No reference case. Same edits of oracle, revision, listing and pins.

**Gate:** NATIVE (reds: the table).

### T046 — [P] The helper's own cases (red)

**Files:** `plugins/shared/tests/{test_presentation_helper_styles.cpp,test_presentation_helper.cpp,test_presentation_helper_panels.cpp,test_presentation_helper_bindings.cpp}`. **Proves:** FR-001, FR-003, FR-005, FR-007. **Text:** plan 3.1, 3.2, 7.3, 7.4.

**Test first,** tags `[presentation][helper]`:
- `Shared_PresentationHighlightStyles`: the seven names in order, `demo_focus` first; `highlightStyleNamed` for each and for an unknown name; `highlightDrawingAt` for every look before 0, at 0, 150, 300 and 600 ms and at 5000 ms against FR-001's numbers, linear and clamped, `moving` false from the look's end on; `highlightReach` 12 for `glow`, 44 for `snap`, else 0.
- `Shared_PresentationHighlightViews`: the view's rectangle is the element's plus the reach; a measuring view is exactly the element; `refreshMovement()` is true while the look moves, once more after its end, then false; mouse disabled on both classes; the shade's clear rectangles, also overlapping ones and ones at the frame's edge, give disjoint pieces that
  cover the rest without a gap.
- `Shared_PresentationHighlightState`: the same style again keeps the movement and changes the mark; another style replaces the view and starts anew; the same style and mark is a no-op, another style is not; one shade for two elements of look A, gone with the last; order of the children: editor, shade, highlights, tooltip, preset browser, menu.

`Shared_PresentationHelperViewRoster` expects three view classes. **Gate:** NATIVE (reds: the table).

### T047 — [P] Engine cases: a take with areas (red)

**Files:** new `tests/unit/engine-measure.test.ts`, `tests/unit/measuring-no-place.test.ts`. **Proves:** SC-005 (run), SC-007. **Text:** plan 2.2, 7.2 rows 005 and 007.

- `engine-measure.test.ts`, whole runs on the fake host with lists given through `EngineDeps.neededAreas`: every clause of row 007: the operations equal the expected list; sample order; three shots with two pairs give two areas; times in the log; no `presentation_changed_unexpectedly`; `visibleChanges` and `markers` given to `finish` equal those of the same segment without a
  list; the counter-case with a real unexpected change, reported once; the file's `sha256`, width and height are those of the promoted recording, and the manifest has one `element-areas` entry; without a list no file, no entry and the messages of the base.
- `measuring-no-place.test.ts`: a full run with a rectangle of four unlikely numbers: none of them and no pair is in a message, log, finding, event or console line, and every message is valid by its schema. The same search finds a planted number.

**Gate:** ORCH (reds: the table).

### T048 — [P] Engine cases: failures and the seam (red)

**Files:** new `tests/unit/engine-measure-failures.test.ts`, `tests/unit/engine-needed-areas.test.ts`. **Proves:** SC-008, SC-007 "the seam". **Text:** plan 7.2 rows "007, the seam" and 008, 3.15.

- `engine-measure-failures.test.ts`: refusal, unusable picture, failing write, failing record, and an abort in each step of the measuring: category and reason, retry class, earlier files and manifest bytes untouched, panic sent, reset done, attempt folder kept as today; "the finding" with its four clauses; "an earlier file": a take after the shot is gone leaves no
  `element-areas.json` and no entry, and a promotion that fails at the removal, at the `forget` or at a later record puts file and entry back, byte for byte.
- `engine-needed-areas.test.ts`: an unknown element, one without `highlight`, a popup, a tooltip, an `afterAction` that is no layout action of this segment, and 17 areas are each refused as `engine_defect` and nothing is promoted; a valid list is measured with an unchanged schedule; the seam is asked once, after the content; a copied `CompiledDemo` and one with other
  `neededAreas` are still refused by `requireIssuedFor`.

**Gate:** ORCH (reds: the table).

### T049 — [P] The opt-in cases with the real host

**Files:** `tests/host-real/metadata-fixture.test.ts`; new `tests/host-real/measure-fixture.test.ts`. **Proves:** SC-020 (stored schema), SC-037 (rules). **Text:** plan 7.4, 8.4 "Real host, agent", 8.5 step 5.

`metadata-fixture.test.ts`: the stored schema declares `measure_dark` and `measure_light` and the new revision. `measure-fixture.test.ts`: `measureElements` against the real host and the fixture plugin, without a recorder: the operations end in order, two areas in two states, each at most 500 ms and the fixed part at most 1000 ms, the events are contract-valid. It opens a window,
so it runs only with `KRATE_DEMO_PRESENTATION_EDITOR=1` as `presentation-fixture.test.ts` does. No agent sets it. Verify with typecheck and eslint; T070 runs the first file. **Gate:** ORCH (typecheck, lint).

### T050 — [P] Lane B23, both modes

**Files:** new `EV/lane-b23.mjs`, `EV/lane-b23.test.mjs`. **Proves:** SC-023, SC-032 (rules). **Text:** plan 10 rows B23 first and B23 final; spec SC-023, "Lanes".

**Test first,** on planted records and with injected seams, one good record passes and one bad for each check is refused:
- both modes: a switch ON before or after the build is exit 2 or a failed check; a warning in the log; a changed listing of the system folders; `metadata` without a measuring style or with revision 1; no build target other than the four of the plan; `-m:2 /nr:false`;
- `final`: `KRATE_PRESENTATION_API` not OFF in the OFF tree; a gate log without `Profundum_ProcessAllocatesNothing` or `Seraphis_ProcessAllocatesNothing`; `check-presentation-absent.js` with 1 on an OFF bundle or 0 on an ON one; a fingerprint pair that differs; pluginval's exit code other than 0; `highlightStyles` or `schemaRevision` other than in the committed metadata
  fixtures; `export-pack` failed; the OFF tree is deleted also after a failed check, by its full name;
- the OFF gate has `--base <phase base> --share 4` and the filter of SC-023.

**Implement.** Patterns: `lane-b17-build.mjs` and `off-tree.mjs` of Phase 17; pluginval by path, at strictness 5, behind the profile. Records: `<records>/lane-b23-first/` (with both snapshots and the hashes of host and plugins), `<records>/lane-b23/`. **Gate:** EVID. Deferred to the main loop.

### T051 — [P] Lane S23: the five clips and the choice

**Files:** new `EV/lane-s23.mjs`, `EV/lane-s23.test.mjs`. **Proves:** SC-029 (rules). **Text:** plan 10 row S23; spec SC-029.

**Test first.** The generated `demo.json` is version 1, valid against the snapshot of B23 first by `krate-demo validate`'s own function, and has five segments: one for each look by name and one with `demo_focus`; in each a ramp sweeps Weight while it is highlighted; a snapshot without one of the looks is refused (2). `choose` refuses an unknown look, a look twice, `--keep` of the chosen one,
and a run without the five clips. `result.json`: `{ look, keep[], binaries, date }`, redacted. A still is the plugin's window only.

**Implement.** `record` seeds the project, runs `krate-demo validate` and `krate-demo run` as child processes, cuts clips and stills with FFmpeg into the scratch folder, copies `still-<look>.png` to the record. The lane sends nothing to the host itself. **Gate:** EVID. Deferred to the main loop and the user.

### T052 — [P] Lane M23: the first real measuring

**Files:** new `EV/lane-m23.mjs`, `EV/lane-m23.test.mjs`. **Proves:** SC-037 (rules). **Text:** plan 10 row M23; spec SC-037.

**Test first,** on a planted schema, planted rectangles and records: the rule that picks at least five elements (one at the editor's edge, one under 40 units, one section, two more, all with whole-unit edges) and four layout actions before the last, and refuses a schema that has none; at 100 % exact, at 150 % each side within 1 px of 1.5 times; one side 2 px away, an area of 501 ms,
a fixed part of 1001 ms, a refused area, a failed take, and four elements are each refused; hashes other than those of B23 first are exit 2; a red `measure-fixture.test.ts` ends the lane.

**Implement.** First `measure-fixture.test.ts` with its variable, then `Profundum_ReferenceRects` through the profile, then two recordings (100 % and 150 % by `zoomSeed`) of a validated version 1 file by `createExecutionEngine({ neededAreas })` with `shotIndexes: []`; `validate`, `compile` and the schedule are the production ones. `<records>/lane-m23/result.json` holds measured and
expected sizes. **Gate:** EVID. Deferred to the main loop.

### T053 — [P] Lane A23: AddressSanitizer

**Files:** new `EV/lane-a23-asan.mjs`, `EV/lane-a23-asan.test.mjs`. **Proves:** SC-038 (rules). **Text:** plan 10 row A23.

**Test first.** `REQUIRED_CASES` has by name, for each plugin, the cases that lane A17 requires and `_PresentationConformance`, `_HighlightLook`, `_HighlightMeasureStyles`, `_PresentationSchemaRevision`, `_HighlightLookSeveral`, `_HighlightLookPartialRedraw`, `_HighlightLookCleanEnd`; for the fixture those of A17, `KrateDemoFixture_PresentationConformance`,
`KrateDemoFixture_ConformanceNegatives_Behaviour`, `KrateDemoFixture_MeasureStyles`. Each name exists in a source file of the tree (a source check). A log without one of them, with an ASan report, or with a red shard is refused; a switch ON is exit 2.

**Implement.** Pattern `lane-a17-asan.mjs`: `build-asan`, `ENABLE_ASAN`, both installs OFF, `RelWithDebInfo` as the repository's rule says, capped; `run-gate.js --share 4` with the filter of plan 10, `_PresentationSchemaRevision` by name in it. **Gate:** EVID. Deferred to the main loop.

---

## G6 — The looks and the engine [P]

Each task makes the reds of G5 that belong to it green. Headers of T020 are frozen. The C++ of T060 to T062 is built by the gate.

### T060 — [P] The table and the arithmetic

**Files:** `HELPER/presentation_highlight_styles.cpp`. **Red case:** `Shared_PresentationHighlightStyles`. **Text:** plan 3.1, spec FR-001, FR-003, FR-008.

The seven rows in the plan's order. All movements linear in time and clamped at both ends. Constants of FR-001 in one place, in design units. No allocation, no clock. **Gate:** NATIVE.

### T061 — [P] The views

**Files:** `HELPER/presentation_overlays.{h,cpp}` (private members only in the header). **Red cases:** `Shared_PresentationHighlightViews`; `<Plugin>_HighlightLook`, `_HighlightMeasureStyles`, `_HighlightLookPartialRedraw`. **Text:** plan 3.2 (first four bullets), PD2, PD3.

- `draw` reads the clock itself. A measuring view is the element's rectangle and fills one that is 2 units larger, so its edge comes from the aliased clip only.
- The shade: the frame without the union of the clear rectangles, cut into rows of disjoint pieces; each piece through `VSTGUI::ConcatClip`, never `setClipRect`; an empty intersection draws nothing.
- Frames just inside the element's edge; the halo in one-unit rings outside; `snap`'s frame at `frameOutset`; the tint over the element. Mouse off on both classes.

**Gate:** NATIVE.

### T062 — [P] State, editor, provider

**Files:** `HELPER/presentation_{view_state,editor,provider,operations}.{h,cpp}`, `HELPER/presentation_element_table.cpp`. **Red cases:** `Shared_PresentationHighlightState`; `<Plugin>_HighlightLookSeveral`, `_HighlightLookCleanEnd`, the pinned style lists. **Text:** plan 3.2, R7.

- The request's style, or index 0, travels with the queued operation into `changeViews`; `holdsAlready` compares mark and style; `hasRoomForHighlight` and `sameHighlight` keep their rules; an undeclared style keeps `undeclared_style`.
- `setHighlight`: the same style changes the mark and keeps the movement, another replaces the view. `refreshHighlight` asks for a redraw only when rectangle, visibility or movement changed; each request counts in `overlayRedraws()`.
- `refreshShade` keeps one shade while an element of look A shows; a second one joins the full darkness. The order of the children stays editor, shade, highlights, tooltip, preset browser, menu.
- Every view call stays on the UI thread (`setHighlight`, `refreshOverlays`, `draw`).

**Gate:** NATIVE.

### T063 — [P] The engine measures

**Files:** `src/engine/segment.ts`, and in `src/engine/` only modules that `segment.ts` alone needs for this (`pieces.ts`, `fs.ts`); not `run.ts`, `index.ts`, `measure.ts`. **Red cases:** T047, T048. **Proves:** SC-005, SC-007, SC-008. **Text:** plan 2.2, 3.6 (`segment.ts` and "The seam"), 3.15.

- `#finishTake`: markers and visible changes first; with areas: wait to `max(contentEnd, last visible change + uiResponseMs)`, end the tracking, measure, `finish` with the range; without: today's order.
- The seam is asked once after the content; each entry is checked (declared element, offers `highlight`, no popup or tooltip, `afterAction` null or a layout action of this segment, at most 16); otherwise `EngineError('invariant')`.
- After `#checkFiles`: `readAreas`, then `<attempt>/element-areas.json`, checked against its schema. `#promote` and `#rollback` treat it as the fourth file; without areas an earlier file is backed up and removed and its entry forgotten, and a rollback restores both.
- `onAbortOrPause` stays armed until `finish` has returned.

**Gate:** ORCH; `engine-base-messages.test.ts` stays green.

---

## G7 — Closing the first half (sequential)

### T070 — Real host, warnings and clang-tidy of the first half

**Files:** new `EV/records/first-half.md`; fixes only in files of G3 to G6. **Proves:** SC-036 (first part), SC-020 (stored schema). **Text:** plan 8.4, spec SC-036.

1. **The cases can fail.** One build with three planted defects in `HELPER/`: the halo 9 units wide, the shade's clip replaced instead of narrowed, `measure_light` one unit too small. `Profundum_HighlightLook`, `_HighlightLookPartialRedraw` and `_HighlightMeasureStyles` are red by assertion; quote the lines; revert, and show `git diff` without them.
2. **Real host, no editor:** the command of plan 8.4 for `metadata-fixture.test.ts`, green. `KRATE_DEMO_PRESENTATION_EDITOR` is not set.
3. **The log of SC-036:** remove the object folders that plan 8.4 names, each by its full name below `build/krate-demo-probes`, build the seven targets with `-m:2 /nr:false`, detached, and give that log to `tools/check-build-warnings.js`: 0. Every changed `.cpp` is named in the log.
4. **clang-tidy:** `build/windows-ninja` has the option ON and both installs OFF (reconfigure when a new file is missing from `compile_commands.json`); `./tools/run-clang-tidy.ps1 -Target <shared|profundum|seraphis|krate-demo> -Base <phase base> -BuildDir build/windows-ninja -Jobs 4`, one target after the other: 0 findings, more than 0 files each.
5. The gate filter of plan 8.4: green; `Profundum_ProcessAllocatesNothing` and `Seraphis_ProcessAllocatesNothing` run by name; `lint-audio-thread-allocations.js`, `lint-presentation-api-guard.js`: 0. `git diff --name-only <phase base>` has no `.uidesc`.

`first-half.md` holds the commands and their last lines. **Gate:** NATIVE, ORCH.

### T071 — `lanes.md`, first version

**Files:** new `EV/lanes.md`. **Text:** plan 10; spec "Lanes". Entries for B23 first, S23, M23 in the form of `specs/krate-demo-phase17/evidence/lanes.md`: SC, who, what the user does first, exact command, what it does, record, pass, on a red, status; the rules shared by all lanes (redaction, switches, restarts). It says that a failed M23 ends the phase here, and holds the resume
arguments of T080. **Verify:** `node tools/lint-serial-test-runs.js`. **Gate:** NATIVE, ORCH (the group's).

---

## G8 — First stop (sequential)

### T080 — Look for the results of B23 first, S23 and M23

**Files:** new `EV/records/first-stop.md`. It starts nothing and changes no code.

1. `<records>/lane-b23-first/result.json`: passed. `<records>/lane-s23/result.json`: passed, with `look` (one of `spotlight`, `glow`, `snap`, `tint`) and `keep`. `<records>/lane-m23/result.json`: passed. All three name the same hashes of host and plugins, and each file is committed.
2. All there: `first-stop.md` gets the look, the kept ones and the three dates. Done.
3. Anything missing or not passed: **`blocked`** (the planned stop), no file written. Name the lane, its command from `lanes.md` and the resume arguments of "Dispatch instructions". **M23 failed:** say so first; no task of the second half may start, because parts C, D, E and G depend on it.

**Gate:** none.

*(The main loop adds one dated line here before it resumes.)*

---

# Second half

Every task of this half first checks that `EV/records/first-stop.md` exists; without it, `blocked`.

## G9 — The chosen look (sequential)

### T090 — `demo_focus` is the chosen look; the others go

**Files:** `HELPER/presentation_highlight_styles.{h,cpp}`, `HELPER/presentation_overlays.{h,cpp}`, `HELPER/presentation_editor.{h,cpp}`; `plugins/shared/tests/test_presentation_helper{,_styles,_panels}.cpp`; `{PR,SE}/tests/unit/presentation/{presentation_highlight_look_test,presentation_highlight_test,presentation_errors_test,presentation_schema_test,presentation_conformance_test}.cpp`;
`TH/presentation_highlight_look_probe.h`. **Proves:** SC-018 (after the choice), FR-002. **Text:** plan 3.1 last bullet, 8.5 step 7, C6, C13.

**Test first.** The list of looks in the two plugin files becomes `demo_focus` and the kept ones; the pinned lists become `demo_focus`, the kept looks, `measure_dark`, `measure_light`. Red against today's table; quote it.

**Implement.** `demo_focus` points to the chosen look. Rows, enumerators, constants and branches of `Frame` and of every look that nobody chose or kept go. Without look A the shade view, `refreshShade` and its row in the class lists go too, with the cases of the shade; the shared probe keeps only bodies that still have a caller. The listings do not change and the revision stays 2.
Pixels of `presentation_highlight_test.cpp` are those of the chosen look.

**Gate:** NATIVE.

### T091 — Metadata fixtures, the names of the looks, the authors' texts about them

**Files:** the metadata fixtures of Profundum and Seraphis below `tests/fixtures/demo-files/` (and `tests/fixtures/authoring/` where one is a copy) that hold a presentation schema, and the fixture plugin's own snapshot (correction 21); `authoring/{FORMAT,AUTHORING}.md` (only the styles and when to highlight); the tests that name `highlightStyles` or the revision of these fixtures; new `EV/highlight-styles.test.mjs`.
**Proves:** SC-018 names, FR-012 (first part). **Text:** plan 8.5 steps 7 and 8, 7.2 row "018, names", 3.14.

**Test first.** `highlight-styles.test.mjs`: the names in the table of `presentation_highlight_styles.cpp` equal the choice of `<records>/lane-s23/result.json`; 0 string literals or enumerators of another look below `plugins/shared/src/presentation/`; `highlightStyles` in schema and capabilities of each changed fixture equal the same list. One planted name is found.

**Implement.** The snapshots of `<records>/lane-b23-first/` with `highlightStyles`, in the schema **and** in the capabilities, replaced by the final list. Never the lists of B23 first as they are: they still name all four looks. A fixture that pins something else than the plugin's present schema keeps its content; only the revision and styles change. `FORMAT.md` describes each look that is left
in one sentence, without `measure_`; `AUTHORING.md`: highlight the control that changes, from just before the change until just after, one at a time.

**Gate:** ORCH; EVID.

---

## G10 — Demo file version 2 and the shared surface of the video (sequential)

The main loop commits G10 and G11 together (FR-021).

### T100 — Demo file version 2, its format text and its examples

**Files:** `contracts/demo-file/demo-file.schema.json`, `contracts/demo-file/fixtures/**` (new `shot-*.json`; `invalid/schema-version-2.json` becomes `schema-version-3.json`), `contracts/demo-file/demo-file-contract.test.mjs`; `contracts/catalog/catalog.schema.json` with fixtures and test; `src/validator/{schemas,types,gate,schema-findings}.ts`, the version texts in `rules.ts`;
`src/cli/status.ts` (its constant goes away); `src/authoring/build-pack.ts`; `authoring/FORMAT.md`; new `authoring/examples/{profundum,seraphis}/walkthrough-emphasis.json`; `src/authoring/examples.ts` only if its name rule refuses them; `tests/fixtures/demo-files/rules/schema_version_unsupported/**`;
`tests/unit/{demo-versions,reports-before,gate,status-cli,schema-findings,format-doc,catalog-complete,authoring-catalog,authoring-examples-profundum,authoring-examples-seraphis,authoring-pack-profundum,authoring-pack-seraphis,validator-schemas}.test.ts`. **Proves:** SC-001, SC-002, SC-016 (format), FR-013 to FR-015, FR-021, FR-022. **Text:** plan 3.4 (`schemas.ts`, `types.ts`, `schema-findings.ts`), 3.14, 4.1, C7.

**Test first.**
- Contract: one valid fixture per kind in version 2; one invalid for each missing, extra or misplaced member of FR-014 and FR-015; `fromMarker` without `show`; `kind: "highlight"`; every new member in version 1; version 3.
- `demo-versions.test.ts`: "version 2 is accepted", "version 1 refuses each new member" (rule and path), "version 3 names both versions", "status reads version 2". The first case, the reports of the base, stays green unchanged. `reports-before.test.ts`: correction 14.
- `schema-findings.test.ts`: no finding for the keyword `if`; an unknown `kind` gives one finding with the five names; `` `fromMarker` is only allowed together with `show` ``.
- `format-doc.test.ts`: every member of a shot and each kind is named, and one runnable example per kind, validated as version 2. `formatVersion` is 2 and equals the highest version. The two new examples are valid, use all five kinds and carry no coordinate.

**Implement.** The fragment of plan 4.1; `shotNote` is today's `$defs/shot` unchanged. `demoSchemaVersions()` reads the enum; gate, rule texts, `status` and `formatVersion()` use it. `DemoFile.schemaVersion` is `1 | 2`. `FORMAT.md`: title, `schemaVersion` row, section "Shots" with what plan 3.14 lists except rules and limits (T101). The examples use elements that the fixtures of T091
declare; no moment of a shot depends on a rule that is only checked from T110 on without satisfying it: read FR-017 and FR-018 while writing them.

**Gate:** ORCH.

### T101 — Rules, limits and the places where they are listed

**Files:** `src/validator/{rules,limits,semantic,semantic-shots}.ts`; `contracts/validation-report/validation-report.schema.json` with fixtures and test; `authoring/FORMAT.md` (rule and limit rows); `tests/unit/{reports-before,demo-versions,validator-registry,validator-tables,limits-schema,validation-report-limits,validator-shapes,format-doc,catalog-complete,authoring-catalog,authoring-doc}.test.ts` and
`tests/fixtures/authoring/**` where they hold the limits. **Proves:** SC-016 (rules, limits). **Text:** plan 3.4 (LIMITS, `rules.ts`), 4.

**Test first.** The registry has `unknown_shot_marker`, `shot_time_invalid`, `shot_conflict`, `shot_layout_changes`, `shot_not_measurable`, each in the report's closed list, in `FORMAT.md` and with a severity; no total is pinned (rule 6). `reports-before` and `demo-versions`: correction 13. `LIMITS` has `shotMsMin` 1000, `shotMoveMsMin` 2000, `areasPerSegmentMax` 16, `calloutCharactersMax` 60,
`comparisonLabelCharactersMax` 24, equal to the schema's bounds and named in `FORMAT.md` and the catalog.

**Implement.** All lines, and in `semantic-shots.ts` the final signatures `activeShots`, `neededAreas`, `areasOfShot`, `checkShots` with the types of plan 3.4. `semantic.ts` calls `checkShots` after the segment, marker and presentation checks; as a placeholder it returns no finding. The other three throw `not implemented yet (T110)`. **Gate:** ORCH (red: the table).

### T102 — The assembly's contracts, types and module signatures

**Files:** `contracts/assembly/{assembly,render-configuration}.schema.json`, new `contracts/assembly/card-template.schema.json`, their fixtures, `contracts/assembly/assembly-contract.test.mjs`; `src/assembly/{index,schemas,constants,layout,compositor,ffmpeg,deps,configuration}.ts`; new placeholders `src/assembly/{shots,shot-geometry,strip,segoe-widths,template}.ts`; in `src/assembly/{graph,text,render}.ts` only
the signatures below; `tests/unit/{assembly-schemas,assembly-scaffold,assembly-layout,assembly-default-unchanged,interfaces,assembly-configuration}.test.ts`. **Proves:** SC-015 (contract), SC-016. **Text:** plan 3.8 last bullets, 3.9 to 3.12, 4; correction 2.

**Test first.** Every new member of `Assembly` is accepted and refused when misspelled or outside its bounds; the assemblies of the phase base stay valid; `template` accepts `krate-audio` and refuses `../x`, an upper-case name and a number; `card-template`: valid, missing member, wrong colour, version 2. `TEXT_ROLES` and `UPRIGHT_ROLES` have `comparison_label` (correction 16); the compositor has its five operations and `warnings`. `assembly-default-unchanged.test.ts`: correction 15.

**Implement.**
- All optional members of plan 3.11 and 3.12 (`parts`, `callouts`, `strips`, `cards`, `settings.template`), absent when unused; `AssemblyInput.shots?`, `.areas?`, `SegmentRecording.markers?`; `EffectiveSettings.template?`; `ToolJob.input?`. `index.ts` stays types only.
- `VideoCompositor.warnings(input)`, which returns `[]` for now. New modules with the signatures of plan 3.9, 3.10 and 3.12 that throw with the task's number, `canvasShapeOf(canvas, video, profile)` of plan 0.2 among them (T114).
  `layout.ts` exports the heights of its two bands.
- **Frozen between T135 and T136:** `filterGraph(assembly)` numbers the inputs itself: recordings, audio and chapters as today, then the strips in the order of `strips`, then the logo once per card that shows it. A new pure function `extraInputs(assembly)` in `graph.ts` returns that list as `{ strip: k } | { logo: 'opening' | 'closing' }`, here `[]`; `render.ts` turns
  each entry into a path. Nobody else counts inputs. Without parts, strips and cards every text and argument is today's.

**Gate:** ORCH; `assembly-unchanged.test.ts` stays green.

### T103 — The demo-file part `shots` and conditional inputs: rows and types

**Files:** `src/project/{kinds,parts,record,staleness}.ts`, `contracts/project/project.schema.json` with fixtures and test, `tests/unit/{rules-table,manifest,parts}.test.ts`; `specs/krate-demo-phase16/evidence/acceptance-checks.mjs` (`missingInputs`, correction 20). **Text:** plan 3.7, C9.

**Test first.** `rules-table.test.ts`: `assembly-config` and each of the four `published-*` kinds end with `{ part: 'shots', when: 'shots' }` and `{ set: 'element-areas', when: 'shots' }` (correction 18); `partName` has `shots`; `PART_SOURCES` names its member. The manifests of the phase base keep their bytes.

**Implement.** The rows and `when?: 'shots'`; one function `conditionHolds(document, manifest, input)` that `record.ts` and `staleness.ts` ask, here always false for a conditional input, so nothing is written or compared: today's behaviour. T118 fills it. **Gate:** ORCH.

### T104 — Test helpers of the video half

**Files:** `tests/helpers/{assembly-project,fake-ffmpeg,build-assembly-child}.ts`, `tests/assembly-real/{media,read-back,project}.ts`, `tests/unit/{assembly-project-helper,assembly-helpers}.test.ts`, `tests/assembly-real/helpers.test.ts`. **Text:** plan 7.1.

**Test first.** `assembly-project` takes shots, areas, markers and a template, and without them builds the same project as before (byte-equal manifest). `fake-ffmpeg` knows the strip's encode call, records the number and size of the piped frames, and still refuses an unknown call. In `tests/assembly-real/helpers.test.ts`, on generated frames without FFmpeg where possible: a recording with a
coloured rectangle at a given place and the frame number in each frame; `edgesOf(frame, colour)` finds edges at whole and at quarter pixels within 0.1 px; the strip's column reader returns known columns; a colour at a place in BT.709.

**Implement.** `media.ts` never imports vitest: lane P23 uses it in plain Node. The real-FFmpeg cases of `helpers.test.ts` run in T161. **Gate:** ORCH.

---

## G11 — Rules, geometry, strips, template, documents and lanes [P]

### T110 — [P] The shots' rules and the needed areas

**Files:** `src/validator/semantic-shots.ts`; new `tests/unit/validator-shots.test.ts`, `tests/fixtures/demo-files/rules/{unknown_shot_marker,shot_time_invalid,shot_conflict,shot_layout_changes,shot_not_measurable}/**`; new pairs in the folders of the reused rules `unknown_demo_segment`, `unknown_element`, `unsupported_action`, `presentation_unavailable`, `element_unavailable`; the pinned `reject.txt` of the new pairs, written with `npm run pin:reports` (only those may change).
**Proves:** SC-003, FR-016 to FR-018, FR-024, FR-051. **Text:** plan 3.4 with its bullets, 7.2 "The triggers of SC-003".

**Test first.** Every row of the trigger table: one refused and one just accepted file, each trigger on its own, with the exact rule and path; the 25 ordered pairs of kinds in one table, the allowed ones exactly those of FR-018, `callout` with `zoom` only for the zoom's element or one inside it; shots that touch are accepted; one refusing file for each layout action, panel `open` and `close`
included, popup `open` accepted; a layout action at the shot's start accepted; two actions at one moment keep the file's order; one finding only for a shot with an unknown segment or marker; an element that a panel covers at the start. `activeShots`: none for version 1, notes left out, a marker time in the file's own times. `neededAreas`: each pair once, sorted by layout action and
element, `shotIndexes` in file order, a comparison's "before" with its own moment; `areasOfShot`: `before` first.

**Implement.** With `followView`, `coveredBy`, `EXPANSION_ACTIONS`; `shot_not_measurable` asks the snapshot itself. A fixture folder has the form that `validator-rules.test.ts` reads. **Gate:** ORCH.

### T111 — [P] The measuring styles stay hidden

**Files:** `src/validator/{tables,semantic-host}.ts`; new `tests/unit/measure-styles-hidden.test.ts`. **Proves:** SC-004, FR-019. **Text:** plan 3.4 "Measuring styles stay hidden".

**Test first.** With a snapshot that declares both: no string that begins with `measure_` in the catalog and in any file of the pack; `highlight` with either is `invalid_action_arguments` and the message does not list them; every other declared style is accepted; the snapshot still has both. **Implement.** `presentationTable` leaves them out; `semantic-host.ts` asks the table. **Gate:** ORCH.

### T112 — [P] `AUTHORING.md`

**Files:** `authoring/AUTHORING.md`, `tests/unit/authoring-doc.test.ts`. **Proves:** SC-016, FR-012. **Text:** plan 3.14.

**Test first.** Each of the five kinds has a sentence about when it helps; "new files have version 2"; the rule about highlighting (T091) is still there; emphasis helps only when it is rare; one area belongs to the values at the end of the content; no plugin name, no `measure_`, no place. **Implement.** Short texts, one skeleton with a zoom and a callout. **Gate:** ORCH.

### T113 — [P] No coordinate

**Files:** `tests/unit/no-coordinates.test.ts`. **Proves:** SC-005 (schemas), FR-023. **Text:** plan 7.2 row 005; spec FR-023 with its table.

Extend, do not copy: two more start schemas (`execution/execution-log`, `capture/capture-record`), four more names (`offset_x`, `offset_y`, `offsetX`, `offsetY`), nine more exceptions by pointer with their reasons. Exactly 23 pointers, each still there; every name is reported when planted; the demo-file schema has 0 of its own in both versions; `contracts/assembly/` is no start.
Red first: the two schemas are added before the exceptions. **Gate:** ORCH.

### T114 — [P] The geometry

**Files:** `src/assembly/{shot-geometry,segoe-widths}.ts`; new `EV/segoe-widths.mjs`, `EV/segoe-widths.test.mjs`, `tests/unit/{shots-view,shots-callout}.test.ts`. **Proves:** SC-011, SC-012. **Text:** plan 3.9 (Movement, View, Callout, Change of size), 3.11 `SourceRect`, `RestingView`; PD12 to PD14; spec SC-011, SC-012; plan 0.2.

**Test first.**
- `canvasShapeOf` over the three canvases and three recording sizes of correction 11: the rows of plan 0.2's table and of plan 3.9's exactly; `freeStrip` is null on a wide and on a square canvas; the picture's area touches no band.
- `shots-view.test.ts`: `viewOf` over 5 recording sizes × 9 places: margin 15 %, proportions, at least 40 % of the width, inside the recording, the element inside the view; 100 % against 150 % recordings; `restingView`: the view in effect at most half a video pixel from the wanted one, crop and cut on whole pixels; `progress`: 0 before, exactly 1 on the last frame, never falling; `pictureDuring`: the two
  ends exact, edges only in one direction.
- `shots-callout.test.ts`: 3 canvases × 5 sizes × 200 places from a seeded generator: box inside the canvas and outside both bands, 0 pixels in common with the element, the order right, left, above, below; no side fits: at the lower edge of the picture without a line, or the warning of FR-042; the pointer ends on the element's edge and is 3 design pixels wide; the widest text of 60 characters fits in two lines.
- `segoe-widths.test.mjs`: the script reads `hmtx`, `cmap` and `head` of a small font that the test builds; its output for a file is stable.

**Implement.** Everything takes a `CanvasShape`; no function names 16:9. `EV/segoe-widths.mjs <font file>` writes the table once from the installed Segoe UI file (read only); the committed module names that font's version. Printable ASCII, every other character as wide as the widest. **Gate:** ORCH; EVID.

### T115 — [P] The strip's pictures

**Files:** `src/assembly/strip.ts`; new `tests/unit/strip.test.ts`. **Proves:** SC-013 (sources), FR-044 to FR-047, FR-070. **Text:** plan 3.10, PD10, PD11.

**Test first.** Waveform: the peak of the segment gives 0.45 of the height each way; a silent column draws nothing; a constant tone has equal columns in every frame. Spectrum: a tone's highest column is the one for its frequency at 50 Hz, 440 Hz and 12 kHz, at 0.9 of the height; 60 dB below is 0; silence is empty. The window is the last 50 ms at the frame's time, for 30 and 60 frames per second; a freeze
shows an empty strip; a tone that starts shows within 70 ms. A frame is a whole `yuva420p` picture: 33 and 235, chroma 128, alpha 0 for exactly the rows of `opening` and `closing`, else 255; the number of frames is `toFrame - fromFrame`; frames are made one at a time (the iterator reads the source lazily).

**Implement.** `pluginBlock` of `mix.ts`, both channels averaged; the FFT in this file, about 40 lines, no package. **Gate:** ORCH.

### T116 — [P] FFmpeg with an input

**Files:** `src/assembly/ffmpeg.ts`, `tests/unit/assembly-ffmpeg.test.ts`. **Proves:** FR-044 (the pipe). **Text:** plan 3.10 "The pipe", 1.1 last rows, 11 row "The strip's piped frames".

**Test first.** Without `input` the options are today's, `stdio[0]` is `ignore`. With it: a child that reads slowly gets every byte in order and the writer waits for `drain`; one that never reads is ended by the stall limit and by a stop, and the writer ends with it; **a real child process** (`process.execPath` with a short script) that reads 3 frames and exits with 0, then with 3: the job
resolves with that code, no unhandled error, no further frame taken from the iterable. A throwing iterable stops the child and is the job's error.

**Implement.** One handler on `stdin` for every error, whatever its code; FFmpeg's exit code decides. This file stays the only one of `src/assembly/` that starts a process. **Gate:** ORCH.

### T117 — [P] The template

**Files:** `src/assembly/{template,configuration}.ts`; new `branding/krate-audio/{template.json,logo.png}` (the logo is a copy of `docs/assets/logo-512.png`), `tests/unit/{card-template,branding-names}.test.ts`; `tests/unit/publishing-status.test.ts` (one case: a changed template makes a published video stale). **Proves:** SC-015, FR-052 to FR-054. **Text:** plan 3.12, C8, PD17; spec FR-052.

**Test first.** The shipped file is valid and its logo is byte-equal to `docs/assets/logo-512.png`; refusals with the file's name: unknown ID (with the list), `schemaVersion` 2, missing logo; an ID is compared with the list before it is part of a path (`..` never reaches `fs`); changed colour, changed logo and the **removed** member each make the settings differ (`changedSettings` over both
documents), today's cases unchanged. `branding-names.test.ts`: no file under `src/` holds a shipped template's name; one planted name is found.

**Implement.** `shippedTemplates`, `readTemplate` with both hashes; `EffectiveSettings.template` from the configuration. The logo block and the line's growing time are the template's data. **Gate:** ORCH.

### T118 — [P] Conditional inputs and the part `shots`

**Files:** `src/project/{parts,record,staleness}.ts`; new `tests/unit/shots-inputs.test.ts`; `tests/unit/{parts,staleness,record}.test.ts`. **Proves:** SC-009 (rules), SC-010, FR-032, FR-058. **Text:** plan 3.7, C9.

**Test first.** `shots-inputs.test.ts`: without an active shot the manifest has the bytes of the base; with one, both inputs are recorded; used now and not recorded: `part shots changed`; recorded and not used now: the same; `set element-areas changed` after another area; a changed `description` changes nothing; a changed `text`, label, `transition` or marker name changes the part. The same for a recorded published video.
`parts.test.ts`: `shots` as a number, null entries, `show` in a version 1 file, an unknown marker: no throw, and none of them is active.

**Implement.** Raw bytes only, never `activeShots`. The set needs a recorded `element-areas` entry as well. **Gate:** ORCH.

### T119 — [P] Lane R23: the real recording

**Files:** new `EV/lane-r23.mjs`, `EV/lane-r23.test.mjs`. **Proves:** SC-030, SC-029, SC-031 (rules). **Text:** plan 10 row R23 and "R23's search in the video"; spec SC-030.

**Test first,** on small generated pictures and planted records: the search finds a cut-out moved by 7 px and enlarged by 1 % to 1 px, and nothing at a correlation below 0.95; an edge 3 px away is refused, 2 px accepted, with half a recorded pixel times the enlargement added only for an edge between two recorded pixels; the expected place comes from the script's own formula of FR-034 and the reference rectangle (a
source check: neither `element-areas.json` nor `shots.ts` or `shot-geometry.ts` is read for it); a callout whose line ends 4 px from the element is refused; the counter-check with a view moved by 10 recorded pixels must fail, and a lane whose counter-check passes is red; the two time bars; `judge` has the six fixed questions, refuses an open answer (1) and records a "no" as failed; hashes other than B23's are exit 2;
the voice folder appears in no record.

**Implement.** `run --voices <folder>`: the Profundum example at 100 % and 150 %, voices imported, both exported; then `judge`. **Gate:** EVID. Deferred to the main loop and the user.

### T120 — [P] Lane P23: speed

**Files:** new `EV/lane-p23-speed.mjs`, `EV/lane-p23-speed.test.mjs`. **Proves:** SC-031 (rules). **Text:** plan 10 row P23. Pattern: `specs/krate-demo-phase15/evidence/lane-t15-speed.mjs`.

**Test first.** The project's plan is at least 60 s long, has a zoom over half of it and one shot of each other kind; 100 % export and 25 % preview pass, 100.1 % and 25.1 % do not; a busy machine is exit 2. **Implement** with `tests/assembly-real/media.ts` through `loadApp`. **Gate:** EVID. Deferred to the main loop.

### T121 — [P] The trial

**Files:** new `EV/trial.mjs`, `EV/trial.test.mjs`. **Proves:** SC-033 (rules). **Text:** plan 10 row T23; spec SC-033. Patterns: `trial.mjs` and `trial-rules.mjs` of Phase 16.

**Test first.** Planted record folders: accepted with version 2, valid, a zoom, a callout and one other kind, at most five paste-backs; refused: version 1, a missing kind, six rounds, an invalid last file, a changed request, a file that is not the saved reply. **Implement.** `start`, `round <record> <reply file>`, `--check <record>`; the printed request asks for emphasis in the user's words and
names no member of the format. **Gate:** EVID. Deferred to the user.

### T122 — [P] `GUIDE.md`

**Files:** `GUIDE.md` (where it lies today), `tests/unit/guide-doc.test.ts`. **Proves:** SC-016, FR-061. **Text:** plan 3.14, 3.13.

**Test first.** The guide names the five kinds, `"template": "krate-audio"` as the one shipped template (the exception that the document may name; `src/` may not), when a new recording is needed and the line that says so (`missingAreaLine`'s words), that the plugins must be rebuilt, and "A sharp zoom" with `zoomSeed` and 2.5 times. **Gate:** ORCH; `npm run check:plugin-names`.

### T123 — [P] The presentation contract and the implementer's guide

**Files:** `specs/krate-demo/contracts/{presentation-api.md,presentation-implementers-guide.md}`; new `contracts/presentation/highlighting-text.test.mjs`. **Proves:** SC-016 (last clauses), FR-062, FR-069. **Text:** spec FR-062, FR-068 row `presentation-api.md`; plan 7.2 row 016.

**Test first.** Both names of the measuring styles stand in the section "Highlighting"; so does FR-062's sentence about what the host may draw later into a finished video; the guide's entry that FR-062 removes is gone; the contract version is still 1.0. **Verify:** lane P, all files, and Phase 17's `guide.test.mjs`. **Gate:** ORCH; lane P by the task itself.

---

## G12 — From shots to pictures [P]

### T130 — [P] `layShots`

**Files:** `src/assembly/shots.ts`; new `tests/unit/{shots-times,shots-strip-panels,shots-layout}.test.ts`. **Proves:** SC-011 (FR-035), SC-012 (FR-043), SC-013, FR-016, FR-059, FR-071, FR-072. **Text:** plan 3.9, 3.11; PD7 to PD9, PD15.

**Test first.**
- `shots-times.test.ts`: marker times from the capture record's samples; a freeze **at** a moment belongs to what comes after, a live hold likewise, at both ends of a shot; a shot without `fromMarker` starts at the first picture frame of its segment, the first segment's lead-in included; without `toMarker` it ends at the next segment's first frame; the closing movement starts at the end of the voice, and with fewer
  than 2 frames left is a cut.
- `shots-layout.test.ts`: "two zooms that touch": move/move, move/cut, cut/move, cut/cut: one transition from the first view to the second, no part between the rests with the whole recording; one frame apart: back to the whole picture. The parts cover each piece without a gap. A callout over a zoom, on the zoom's element and on one inside it: the pointer ends on the place computed in the test from FR-034; no callout in a frame
  with a moving view or a changing size, each stretch with its own fades. Warnings: 91 % yes, 89 % no; 2.6 yes, 2.4 no; computed for the export's shape in both commands.
- `shots-strip-panels.test.ts`: every clause of row 013, R6 and R9 included; the comparison's two panels and labels; the numbers of plan 3.9's table at 1920 × 1080 and of plan 0.2's table exactly; on 1080 × 1920 a strip leaves the picture as it is.

**Implement** on `shot-geometry.ts`; the names of correction 2 are exported again. **Gate:** ORCH.

### T131 — [P] The report shows the shots

**Files:** `src/validator/{render-text,report}.ts`; new `tests/unit/report-shots.test.ts`. **Proves:** SC-003 (report text and schema), FR-020. **Text:** plan 3.4 "Report text".

**Test first.** One line for each kind under its segment, in words, for example `zoom on main.weight_control, from marker weight_up to the end`; a note prints as today; the report's JSON is valid by the unchanged schema; the reports of the base stay byte-equal; no time or place that the file does not have. **Gate:** ORCH.

### T132 — [P] The schedule names the needed areas

**Files:** `src/engine/compile.ts`; new `tests/unit/engine-compile-shots.test.ts`. **Proves:** SC-007, FR-024. **Text:** plan 3.6 (`compile.ts`).

**Test first.** `neededAreas` only in segments that need one, equal to the validator's; a version 1 file compiles to a deep-equal schedule as before (no member); a run of `walkthrough-emphasis.json` on the fake host measures exactly these without any list given to the seam; the result is frozen and registered as today. **Gate:** ORCH.

### T133 — [P] Reading the areas

**Files:** `src/assembly/areas.ts`; new `tests/unit/shots-areas.test.ts`. **Proves:** SC-009 (rules), FR-031. **Text:** plan 3.8, 3.15; PD18.

**Test first.** `readElementAreas`: `none`, `readable`, and a `problem` with its message for another version, an invalid file, another recording's hash and an entry that is not current; version before schema. `missingAreas`: file order, once per element and state, empty for a file without area shots. `missingAreaLine`: the exact line; the printed command with `<exe>` replaced goes through
`parseCommand`. **Implement.** `runSegmentCommand` of `src/narration/readiness.ts` unchanged; no process is started. **Gate:** ORCH.

### T134 — [P] Callouts, labels and card shapes in the ASS text

**Files:** `src/assembly/text.ts`, `tests/unit/assembly-text.test.ts`. **Proves:** SC-010, FR-039, FR-050, FR-052. **Text:** plan 3.11 (`text.ts`), 3.12 last bullets, 1.1 (drawing scale).

**Test first,** from handmade assemblies: box, pointer and text events on a layer above the titles, with `\p1`, `\p3` and coordinates × 4 from one constant, `\fad` of the callout; hostile text goes through `escapeAss`; labels in the role `comparison_label`; the accent line `\an5\fscx0\t(0,<ms>,\fscx100)`; without callouts and cards the bytes of the base. **Gate:** ORCH.

### T135 — [P] The filter graph

**Files:** `src/assembly/graph.ts`, `tests/unit/assembly-graph.test.ts`. **Proves:** SC-010, FR-036, FR-037, FR-048. **Text:** plan 3.11 with its seven steps, "Colour tags", "The half-pixel correction", "Inputs"; 3.12 (logo); C3 to C5.

**Test first,** exact graph texts from handmade assemblies: a piece without `parts` is today's text, character for character; rest, move (export: scale then `perspective`; preview: the reverse), a move that starts in the middle (`on - 1 + offset`), the corrected corners for one numeric case computed by hand; `resize` through `perspective`; `before` as a second read with `eof_action=repeat`; strip with
`alpha=straight` after the `resize`; logo with its matrix, range and tags; both inputs of every overlay carry `TAG_BT709`; `concat` of parts; `extraInputs` in the frozen order; no input number of today moves. **Gate:** ORCH.

### T136 — [P] Rendering strips and the logo

**Files:** `src/assembly/{render,work-folder}.ts`, `tests/unit/{assembly-render,assembly-thumbnail}.test.ts` (the second only when its helper changes). **Proves:** FR-044, FR-056. **Text:** plan 3.10 "Encoding", 3.11 (`render.ts`), 3.12, 3.15.

**Test first,** with the fake FFmpeg and a handmade assembly: strips come after the audio and before the picture, one after the other, with the exact arguments of plan 3.10 and the right number and size of frames; their files lie in the work folder and are gone at the end, after a failure too; a failing strip gives `tool_failed`, a stall `stalled`, a stop `stopped`, and the old video stays;
a missing or changed logo is refused before anything starts, by a check of its own (correction 17); `ffmpeg` of `work-folder.ts` passes `input` on; without strips and cards the list of calls is today's. **Gate:** ORCH.

---

## G13 — The assembly (sequential)

### T140 — `buildAssembly` with every effect

**Files:** `src/assembly/{build,compositor}.ts`; new `tests/unit/{assembly-shots-same,shots-edges}.test.ts`; `tests/unit/assembly-build.test.ts`. **Proves:** SC-014, SC-035, FR-052, FR-056, FR-057, FR-059. **Text:** plan 3.11 (`build.ts`), 3.12, 7.2 rows 014 and 035; PD16.

**Test first.**
- `assembly-shots-same.test.ts`: a project with a template and all five kinds: two builds byte-equal, the second in a child process; total frames, cues, chapters and audio plan equal those without shots.
- `shots-edges.test.ts`: each kind once from the first frame of a segment and once to its last, between two neighbours: the first and last frames belong to the segment, the neighbours' pieces are unchanged; titles, cues and chapters equal; without `toMarker` the voice hold and the pause at the end are covered.
- `assembly-build.test.ts`: `Assembly.cards`: logo place, colours, line with its time; title and closing lines lower by half of the logo block, and a smaller logo when a line would leave the canvas, on the three canvases of correction 11; no absolute path; without a template the cards of today. `warnings` is pure and equals `layShots`' for the exported canvas. `planThumbnail` is the same with and without shots and template.

**Implement.** `build` keeps its signature. No placeholder of rule 18 is left in `src/`. **Gate:** ORCH; `assembly-unchanged.test.ts` stays green.

---

## G14 — Commands and the real-FFmpeg cases [P]

T153 to T156 are opt-in, off by default and in no gate. They are written with typecheck and eslint and **not run**: T161 runs them one after the other. Every bar is P15's: 8 of 255 code values. Everything is read from the composed video, not from the strip's file or the ASS text.

### T150 — [P] `export` and `preview`

**Files:** `src/cli/{assembly-inputs,export,export-preset,preview}.ts`; new `tests/unit/shots-commands.test.ts`; `tests/unit/{assembly-inputs,assembly-export,assembly-preview,publishing-export}.test.ts`. **Proves:** SC-009, SC-015, FR-031, FR-038, FR-060, FR-071. **Text:** plan 3.8, 3.13, 3.15.

**Test first.** A missing area: `export` and `export --preset` exit 1 with exactly `missingAreaLine`, 0 starts of FFmpeg; `preview` exits 0, prints the line at its end and leaves out that effect as a whole and only that (a comparison with one of two areas too); warnings are printed as `warning: <text>` by all three, with `--preset` for the preset's canvas; an unknown template is exit 2 with the file's name; the markers of the capture record reach the input; without
shots and template the printed text is today's. **Implement.** Areas and template are read under the lock. **Gate:** ORCH.

### T151 — [P] `status`

**Files:** `src/cli/{status,format-status}.ts`; new `tests/unit/status-shots.test.ts`; `tests/unit/{status-format,assembly-status}.test.ts`. **Proves:** SC-001, SC-009. **Text:** plan 3.13 row `status`, 3.15.

**Test first.** One line per missing area under its segment, equal to `export`'s; exit 0; a file that is not validated, was changed since, or has an unknown marker in a shot: one line `element areas not checked: <that check's message>` and exit 0, only when the raw file has an active shot; a template problem reads like a settings problem, for a published video too; without shots today's text. **Implement** with the checks of
`loadNarrationProject`. **Gate:** ORCH.

### T152 — [P] `run --resume` and the summary

**Files:** `src/engine/run.ts`, `src/cli/run-command.ts`; new `tests/unit/run-resume-shots.test.ts`; `tests/unit/{run-cli-run,engine-modes}.test.ts`. **Proves:** SC-009, FR-067, FR-030. **Text:** plan 3.6 (`run.ts`), 3.13, PD18.

**Test first.** `--resume` keeps a segment whose inputs are current although the file's hash changed; the four reasons to record again, one case each: a changed input of the segment, another run configuration, a missing area, an incomplete set of files; a new element in a shot records that segment only, and its message names it; a removed segment is forgotten with four kinds. The summary prints the measuring's
times and no place. **Implement.** `logNamesThisRun` drops `demoSha256` only; `selection` asks `missingAreas`. **Gate:** ORCH.

### T153 — [P] Zoom, rendered

**Files:** new `tests/assembly-real/shots-zoom.test.ts`. **Proves:** SC-024, SC-025, SC-028. **Text:** spec SC-024 (row zoom), SC-025; plan 7.2 rows 024, 025, 028; R4.

Export, preview, and one export each with `instagram-reels` and `square-post`: edges of the coloured rectangle at rest and in every frame of a movement within 2 px of FR-034's place, computed in the test; the frame number right in each frame, so a view never moves a frame; "an edge never goes back" by more than 0.5 px over both movements; `cut` changes in one frame; two touching zooms; no jump where movement and rest meet. **Gate:** ORCH (typecheck, lint).

### T154 — [P] Callout and comparison, rendered

**Files:** new `tests/assembly-real/{shots-callout,shots-comparison}.test.ts`. **Proves:** SC-024, SC-028. **Text:** spec SC-024 (rows callout, comparison); plan 1.1 (drawing scale), 7.2 row 024.

Both on 1920 × 1080, 1080 × 1920 and 1080 × 1080 (plan 0.2). Callout: box and pointer pixels at their places (this fails when the drawing scale is wrong), first and last visible frame, 0 pixels of the element covered, and one inside a zoom. Comparison: the left picture is the frame of `beforeMarker` in every frame, the right one runs; equal size and height; both labels present; the change is a cut; with and without `elementId`. **Gate:** ORCH (typecheck, lint).

### T155 — [P] Strips and cards, rendered

**Files:** new `tests/assembly-real/{shots-strip,cards}.test.ts`. **Proves:** SC-024, SC-028. **Text:** spec SC-024 (rows strip, cards); plan 1.1, 3.10, 3.12, 7.2 row 024.

Both on 1920 × 1080, 1080 × 1920 and 1080 × 1080 (plan 0.2). Strip: its background has the canvas's luma and its drawing 235; the rows above the first one that shows are the canvas's; picture and strip at the places of plan 3.9's table; the peak column of a tone; a tone's start within 70 ms; empty in a freeze. Cards: a coloured test logo and a half-transparent one have their BT.709 colour over the card; the line grows for `entranceMs`; title and closing line inside
the canvas; a template of the test's own in a temporary branding folder. **Gate:** ORCH (typecheck, lint).

### T156 — [P] Added time and sound, rendered

**Files:** new `tests/assembly-real/{shots-holds,shots-sound}.test.ts`. **Proves:** SC-026, SC-027. **Text:** spec SC-026, SC-027; plan 7.2.

Holds of 2000 ms inside a zoom at rest, inside its movement, at the start of a callout and inside a comparison: the frames of the hold show the same view, a movement goes on over it, the neighbour segments are untouched, and the shot reaches the end of the voice. Sound: the same number of frames with and without all effects, decoded difference below -80 dBFS. **Gate:** ORCH (typecheck, lint).

---

## G15 — The whole chain, FFmpeg and the final C++ proof (sequential)

### T160 — Staleness over all commands

**Files:** new `tests/unit/shots-staleness.test.ts`; fixes only in the files of G11 to G14. **Proves:** SC-009, FR-032, FR-067. **Text:** plan 7.2 row 009.

One project through `validate`, `run`, `export`, `status` and `preview` with fakes: for each change of FR-032 (`text`, a label, `transition`, a marker name, a shot whose area is there): `status` shows the recordings current, and the video and a published video stale, `run --resume` records 0 segments, `export` renders. A new element: `export` 1 with the line and 0 starts of FFmpeg, `status` the same line, `preview` 0 with the line,
`run --resume` records that one segment, then `export` 0. A removed segment with areas: `export` exits 0, no entry of it is left, the run record lists four forgotten kinds. A changed description changes nothing.

Red first: with a planted `conditionHolds` that is always false the first case fails; quote it, revert. **Gate:** ORCH.

### T161 — `npm run test:assembly`, red to green

**Files:** new `EV/records/test-assembly.md`; fixes only in `src/assembly/**`, `tests/helpers/fake-ffmpeg.ts`, `tests/assembly-real/**` (defects of a test or helper only) and the unit test that pins a corrected argument. **Proves:** SC-024 to SC-028. **Lane:** FFMPEG.

1. Nothing heavy runs beside it. One file at a time, detached, output in a log of the task's scratch folder: `npx vitest run --config vitest.assembly.config.ts tests/assembly-real/<file>.test.ts`. No tool call longer than 270 s.
2. Show that each new file can fail: one planted wrong value per file, among them the drawing scale × 8, a strip in `gray`, an untagged logo and no half-pixel correction; reverted afterwards.
3. A red is fixed at its cause in `src/assembly/`. A fix that changes an argument or a formula first changes the unit test that pins it. A difference between the fake and the real FFmpeg is fixed in the fake too. Then only that file runs again.
4. When all are green, one full `npm run test:assembly`, P15's files included. When the single runs show that it takes more than about five minutes, it is deferred to the main loop with this command, and the record says so.
5. `test-assembly.md`: FFmpeg version, date, summary line, wall clock, and the measured values of each SC with their bars.

FFmpeg absent, or a result that only a changed bar could satisfy: **blocked**, with the numbers. **Gate:** ORCH.

### T162 — The final C++ proof

**Files:** new `EV/records/clean-cpp.md`; fixes only in C++ files of this phase. **Proves:** SC-036. **Text:** spec SC-036; plan 8.4.

Steps 3 to 5 of T070 again, on the final files (after T090), and the filter of plan 8.4 over all five test programs. `clean-cpp.md` holds commands, last lines and the number of files that clang-tidy read per target. A green result of T070 for a file that did not change since is not repeated by hand; the commands take the whole phase base, so they cover it. **Gate:** ORCH, NATIVE.

---

## G16 — Integration (sequential, last group)

### T170 — Test-edit audit, repository lints, CI

**Files:** new `EV/test-edits.md`.

1. The table `| File | Removed lines | Reason |` with one row for each test file that exists at the phase base and lost a line, from `git diff -U0 <phase base> -- <file>`: below `apps/krate-demo/{tests,host/tests,fixture-plugin/tests}`, `contracts/**/*.test.mjs`, `plugins/{shared,profundum,seraphis}/tests`, `tests/test_helpers`. The reasons come from the tasks' notes and are checked
   against the diff. A row that stands for a dropped or loosened assertion is a finding, and the task returns `blocked`.
2. From the repository root, last line quoted: `node tools/lint-serial-test-runs.js`, `lint-test-scope.js`, `lint-tidy-scope.js`, `lint-odr.js`, `lint-plugin-editor-baseline.js`, `lint-plugin-state-paths.js`, `lint-audio-thread-allocations.js`, `lint-process-allocation-probe.js`, `lint-plugin-presentation.js`, `lint-presentation-api-guard.js`, `lint-demo-no-ai.js`,
   `lint-demo-plugin-names.js`, `lint-apple-globals.js`, `lint-finite-bitmask.js`, `lint-site-seo.js`. No existing baseline file changed.
3. No placeholder is left: no `not implemented yet (T` in `src/`, and no empty test file of T020.
4. **CI additions:** none are needed. `.github/workflows/demo-ci.yml` stays as it is: `orchestrator-windows` runs vitest, the contract globs and `contracts/presentation/*.test.mjs`; `native-windows` builds with the API on and runs the `[presentation]`, `[ui]` and `[lifecycle]` cases of both plugins, `shared_tests`, the fixture's and the host's tests, the warning check and the bundle check. Verify it by
   reading both jobs, name for each new test file and each new C++ case the step that reaches it (`Shared_…` and the fixture's cases included), and quote the steps. If one does not reach a new test, stop: the file is outside the fence.

**Gate:** none of its own (the closing gate).

### T171 — `lanes.md` and PENDING-CI

**Files:** `EV/lanes.md`. **Text:** plan 10; spec "Lanes that need the user or the main loop".

One entry per lane, in the order B23 first, S23, M23 (done; their records), A23, B23 final, R23, P23, T23, CI: SC IDs, who runs it, what the user does first, the exact command from the repository root, exit codes, the record file, pass, on a red, what restarts it. It also holds:
- **A23:** `node specs/krate-demo-phase23/evidence/lane-a23-asan.mjs`. **B23 final:** close every host that has Profundum or Seraphis loaded; `… lane-b23.mjs final`.
- **R23:** one AI-generated voice file per narration entry in a folder outside the repository; desktop unlocked, notifications off, mouse and keyboard left alone; `… lane-r23.mjs run --voices <folder>`, then `judge` with the six questions. **P23:** the machine is left alone; `… lane-p23-speed.mjs`.
- **T23:** a new chat that gets the pack, `manual.html` and the printed request and nothing else; at most five paste-backs; `… trial.mjs start`, `round <record> <reply file>`, `--check <record>`.
- **`npm run test:assembly`:** agent-run, in no gate and not in CI; the main loop repeats it only when `src/assembly/` changed after T161, or when T161 deferred it.
- **Not needed:** `tools/gen-screenshots.js` (a published editor does not change), the CPU lane (no `process()` change, no timing case is reached), a changelog entry.
- **For the main loop to write:** the line of plan 9 for `plugins/profundum/CLAUDE.md`: "`Profundum_ReferenceRects` (hidden, `[reference-rects]`) writes the elements' rectangles for Krate Demo's lanes; it needs `KRATE_DEMO_REFERENCE_RECTS_DIR`."
- **PENDING-CI:** SC-034. `demo-ci.yml` on the roadmap's one pull request, opened by the user: job `orchestrator-windows` for SC-001 to SC-017 and SC-035 without the cases below `EV/`; job `native-windows` for SC-018 to SC-022, its warning check and its presentation bundle check. The run's address goes into `<records>/ci.md`.

**Verify:** `node tools/lint-serial-test-runs.js` and `node tools/lint-test-scope.js` stay green. **Gate:** none of its own.

### T172 — Closing checks

**Files:** new `EV/records/closing.md`. No source change; a red is fixed by the closing gate's fixer in the file that owns it.

Run and quote the last line of each:
1. EVID, all: `node --test "specs/krate-demo-phase23/evidence/*.test.mjs"`, 0 skipped; Phase 17's `guide.test.mjs`; lane P, all files.
2. `git diff --stat <phase base> -- dsp tools .github .claude apps/krate-demo/host/src apps/krate-demo/package.json apps/krate-demo/package-lock.json` is empty for this phase's work, and `git diff --name-only <phase base>` has no `.uidesc` and no `CLAUDE.md` of an agent. Every other changed or new file lies in a **Files** line; the files of `start.md` that were changed before are named apart.
3. The three fixtures of the phase base have the bytes of G2, and the comparisons with them are green: `assembly-unchanged`, `demo-versions`, `engine-base-messages`.
4. `dependencies` and `devDependencies` are those of the phase base. The new files hold no user name, no machine name and no path of a user folder.
5. **PENDING-CI:** SC-034, copied from `lanes.md`. **Deferred lanes, run by no agent:** A23, B23 final, R23, P23, T23, each with its command.
6. What the main loop commits together: G10 and G11 (FR-021).
7. The agents' scratch folders below `F:/tmp/krate-demo-phase23/` are gone, each deleted by the task that made it.

**Gate:** the closing gate. Expected reds: none.

---

## Notes for the comply step

- Until the lanes have run, SC-023, SC-029 to SC-033 and SC-038 are `pending-lane` and SC-034 is `pending-ci`. SC-037 and the choice of SC-029 have their records since T080. SC-017 proves the scripts' rules, not a lane's claim.
- SC-024 to SC-028 are read from `EV/records/test-assembly.md`. They run again only when `src/assembly/` changed after T161.
- SC-012, SC-013 and SC-028 are met only when the wide, the upright and the square canvas are (correction 11).
- SC-018 has two readings: all four looks before the choice (`first-half.md`), the chosen and kept ones after it (T090).
- **Phases 22 and 25** edit the rule table, the catalog schema, `FORMAT.md`, `AUTHORING.md`, `kinds.ts` and the examples too. Whichever phase is built second takes the other's rows as they are.
- The user's own decisions in this phase: the look in S23, the six answers in R23, the trial in T23. R6 and R8 change what shows during the 400 ms in which the picture changes size; the user sees them in the review of the plan.
