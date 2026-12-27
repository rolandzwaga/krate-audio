# Tasks: Krate Demo Phase 19, Rollout to the Remaining Instruments

**Spec:** `specs/krate-demo-phase19/spec.md` (DS1 to DS16, FR-001 to FR-061, SC-001 to SC-035, E1 to E20).
**Plan:** `specs/krate-demo-phase19/plan.md` (0 preconditions and spec corrections, 3 modules, 4 contracts, 5 errors, 7 tests, 8 integration and order, 9 plugin side, 10 lanes, 11 safety, 12 K1 to K13, 13 PD1 to PD16).
**Roadmap:** `specs/Krate-demo-roadmap.md`, "### Phase 19".
**Date:** 2026-12-27. **Branch:** `feat/krate-demo`. HEAD at writing: `47f75fba2`.
**Status:** DRAFT task list. Nothing is implemented, built or run. **Platform:** Windows only.

---

## How to read this file

- Groups run in order. A group marked **[P]** runs its tasks at the same time. Each of its tasks creates new files, or edits an existing file that is no barrel, index, configuration, schema, shared test or
  workflow file and that no other task of the group touches. File lists are pairwise disjoint within a [P] group. This is the reading of [P] of Phases 12, 14 to 16, 18 and 23.
- **Every edit of a shared file is in a sequential group:** helper headers, CMake lists, host headers, contract schemas, pinned interface lists in G3; the plugins' controllers and CMake lists in G4 and G10;
  `rules.ts`, `FORMAT.md`, `AUTHORING.md` in G7; the lint baseline in G9 and G12; `demo-ci.yml` in G12.
- Each task is the executor's binding instruction. Where it names a section of `plan.md`, a PD or an SC row, **that text binds the task as if copied here**, as amended by "Corrections to the plan". Every clause of an SC
  row that a task proves is an assertion.
- **Canonical order: failing test → implement → zero warnings → tests pass.** This phase has no probe task under `apps/krate-demo/probes/`, so there is no exemption.
- Short names. Paths without a prefix are below `apps/krate-demo/`. `H/` = `plugins/shared/src/presentation/helper/`, `ST/` = `plugins/shared/tests/`, `TH/` = `tests/test_helpers/`, `EV/` = `specs/krate-demo-phase19/evidence/`,
  `P16/`, `P17/`, `P18/` = the `evidence/` folders of those phases, `VG/` = `extern/vst3sdk/vstgui4/vstgui/`, `SE/` = `plugins/seraphis/`. `<p>` = a plugin's folder name, `<P>` = its class name. In a command the path is written out.
- **Find code by name, never by line number** (FR-061). The numbers in plan and spec are those of `47f75fba2`; Phases 25, 22 and 23 have moved many of them.
- **No demo-file schema change.** `FORMAT.md` changes twice, each time in the same task as the validator (T081, T084). Example files are written in the schema version, demo types and highlight styles that the tree has then.
- **No `editor.uidesc` change** (so no XSLT), no new C++ test executable, no npm package, no new CMake option. A task that finds it needs one STOPS AND SURFACES.
- Never commit, never push, never trigger CI. The main loop commits; the user opens the one roadmap pull request.

### Preconditions the main loop meets before the build stage

1. Phase 18 is closed, and Phases 25, 22, 23 and 27 are built (FR-061, DS13). T001 checks it. Phase 27 was planned after this list: it changed the editors of all plugins, so T001 also reads `specs/krate-demo-phase27/evidence/moved-names.md` and lists each renamed member that this phase names.
2. `node tools/clean-test-output.js --apply` does not run before the last lanes of Phase 18 **and** of this phase have passed (plan 0.1). It would delete `F:/tmp` and `build/krate-demo-probes`.
3. Spec, plan and this file are committed. `apps/krate-demo/node_modules` exists.
4. **The user has been asked about Vorago** (FR-059), and the answer stands, quoted and dated, in `EV/vorago-ruling.md`. Without the file the phase runs, and the Vorago tasks change nothing.
5. The user has been asked open questions 2 and 3 of plan 13. Without an answer the plan's assumption holds: 3740 is mapped, E10 is deferred.
6. No two phase workflows run in this working tree at the same time.

### Dispatch instructions (read before converting this file into groups)

- **`native_targets`:** `["krate_presentation_helper", "krate_demo_host", "KrateDemoFixture"]`. **Never a plugin bundle target.**
- **`test_targets`:** `["shared_tests", "krate_demo_fixture_tests", "krate_demo_host_tests", "profundum_tests", "seraphis_tests", "gradus_tests", "innexus_tests", "membrum_tests", "ruinae_tests", "vorago_tests"]`.
- **`plugins_touched`:** `["gradus", "innexus", "membrum", "ruinae", "vorago"]`.
- **`args.gate_prefix`:** `node specs/krate-demo-phase19/evidence/test-profile.mjs` (T010 writes it before the first native gate).
- **`args.build_tree.dir`:** `build/krate-demo-probes`; `configure`: the ON command of plan 8.2, word for word.
- **`parallel=true`:** G2, G5, G6, G8, G11, G14, G16. **Sequential:** G1, G3, G4, G7, G9, G10, G12, G13, G15, G17.
- **Gate per group:** G1, G2: none (EVID by the tasks). G3: NATIVE, ORCH, TOOLING. G4: NATIVE. G5, G6: NATIVE, ORCH. G7: ORCH, and NATIVE for T085. G8: NATIVE, ORCH. G9: NATIVE, TOOLING. G10: NATIVE. G11: NATIVE, ORCH. G12: NATIVE, ORCH, TOOLING.
  G13, G15: none. G14: ORCH. G16: none (EVID). G17: closing gate, every lane with `lint-odr.js` and clang-tidy. Reds that are allowed: "Expected reds, by gate".
- **No gate lane reaches files under `specs/`.** A task that writes or changes an evidence script runs lane EVID itself and quotes the last lines.
- **Planned stops** (the task returns `blocked`): T001; T030 to T033 and T120 when a parameter number differs; T150 and T170 for lanes. **Resume so that the task runs again:** the main loop adds one dated line at the end of the task's section, then
  starts the stage with `resumeFromRunId`, `args.retry_tasks: ["T150"]` and `args.retry_epochs: {"G13": 2}` (T001: `"G1"`; T03x: `"G4"`; T120: `"G10"`; T170: `"G15"`), **with all earlier retry arguments repeated**.
  `args.unblock` would count the cached answer as done without looking again.
- **A plugin that a lane holds back** does not hold the others: the main loop names it in `EV/held.md` (`| Plugin | Lane | Since | Why |`). T150 and T170 then pass over it, its tasks in G14 return done with "held back" and change nothing, and its closing
  task says open.
- Any task also stops when it needs a frozen signature changed, an assertion removed, a path outside rule 1, or a ruling that neither spec nor plan holds.

### Rules every task obeys (a task that breaks one is defective)

1. **Scope fence.** Only these paths change:
   - `H/**`; `plugins/shared/CMakeLists.txt`; `ST/**` (presentation helper files and `CMakeLists.txt`);
   - `TH/presentation_*`, new `TH/parameter_list.h`;
   - `host/src/{output_params,process_loop,host_methods,...}` as T022, T076 and T077 name them, `host/CMakeLists.txt`, `host/tests/**`; `fixture-plugin/tests/**`;
   - `contracts/{plugin-metadata,catalog,execution,validation-report,host-protocol}/**`; `src/{metadata,authoring,validator,engine,host}/**`; `src/cli/validate.ts`; `authoring/{FORMAT,AUTHORING}.md`; `tests/**`;
   - `authoring/examples/{gradus,innexus,membrum,ruinae,vorago}/**`; the snapshot folders of the five below `tests/fixtures/demo-files/` (written by lane M19 only);
   - per plugin of the five: `src/controller/presentation_*`, `src/ui/presentation_adapter.*`, the controller's `.h`/`.cpp` **inside `#if KRATE_PRESENTATION_API` only**, `CMakeLists.txt` and `tests/CMakeLists.txt` **inside
     `if(KRATE_PRESENTATION_API)` only**, `tests/unit/presentation/**`, `tests/data/presentation-schema.r1.txt`, `demo/metadata.json`, `CLAUDE.md`; Innexus also `tests/unit/processor/start_state_test.cpp`;
   - `specs/krate-demo/contracts/{presentation-api,presentation-implementers-guide}.md`; `specs/krate-demo-phase19/**`; `specs/Krate-demo-roadmap.md` (two dated corrections); `tools/lint-plugin-presentation-baseline.json` (shorter only);
     `.github/workflows/demo-ci.yml`; `.gitattributes` (one block).

   **Never:** a processor, parameter, state, preset, `plugin_ids.h`, `resources/`, `version.json` or `CHANGELOG.md` of any plugin; `plugins/{profundum,seraphis,iterum,disrumpo}/` (except that their tests run); `dsp/`; `plugins/shared/src/ui/`;
   `presentation_contract.h`, the codec, `contracts/{demo-file,presentation}/`; `fixture-plugin/src/`; `src/{capture,assembly,cli}/` beyond `validate.ts`; `package.json`, the lock file, `tsconfig.json`, lint and vitest configurations; another phase's folder; `.claude/`; any lint.
2. **No Vorago file changes without a yes.** Every Vorago task first reads `EV/vorago-ruling.md`. Without the user's own yes, quoted and dated, it returns **done** with "skipped: no ruling" and changes nothing. No other task needs a result of a Vorago task (SC-034, SC-035).
3. **Never the user's real setup.** Tests use the fixture, invented plugins, or a plugin's controller and processor built in process. Settings go to a redirected folder (`TH/scoped_settings_dir.h`), preset folders to temporary ones (`TH/temp_preset_dirs.h`), files to a
   temporary directory. Never a system VST3 folder, `ProgramData`, `Documents`, the user's settings, a visible window, the desktop, a recorder, FFmpeg or the network in a gate. A test that needs a real host lies in `tests/host-real/` and is opt-in.
4. **Never a lane of the main loop:** no plugin bundle build, pluginval, `tools/gen-screenshots.js`, recording, authoring trial, voice file, CPU lane, CI. The task writes the script, tests its rules on planted data, and returns done with "deferred to the main
   loop at close: run `<script>`". The same for any measurement longer than about five minutes.
5. **One heavy job at a time:** builds with `--config Release -- -m:2 /nr:false`, gates through `tools/run-gate.js --share 4`, clang-tidy with `-Jobs 4`. No tool call longer than 270 s: a longer build runs in the background with a log in the task's scratch folder.
6. **What a [P] task may run:** no C++ build, no `npm ci`. From `apps/krate-demo`: `npx tsc --noEmit -p tsconfig.json` (it judges only its own files), `npx eslint --max-warnings 0 <own files>`, `npx vitest run <own tests>`; and lane EVID on its own scripts.
   In a sequential group a task may make one capped build of the test program it changes and run its own cases by name, through the profile wrapper.
7. **Red first.** Each new case is seen red before the implementation, and the red is quoted. A C++ case written in a [P] group is seen red by that group's gate. Where the code is there already, the task shows the red with a planted wrong input and says so.
8. **Test edits.** No assertion is dropped, loosened or skipped. Each line removed or changed in a test file that exists at the phase base gets a row in `EV/test-edits.md` (`| File | Removed lines | Reason |`, the number that `git diff -U0 <phase base>` counts). Allowed are the
   edits of plan 7.3. Any other stops the task. In a [P] group a task gives its row in its notes, and the next sequential task writes it; T145 checks the whole list.
9. **Exceptions first.** A need that the shared parts do not serve gets its row in `EV/exceptions.md` **before** the change (FR-046). In a [P] group the task gives the row in its notes. A resolution is never code that asks which plugin is running.
10. **No special case.** No name and no element or parameter identifier of a real plugin in `src/`, `contracts/`, `host/src/`, `H/`, `TH/`, `FORMAT.md`, `AUTHORING.md` or an evidence script (the list of data files excepted). Texts use the invented plugin.
11. **The UI thread only.** Nothing of the Presentation API runs on, waits for or blocks the audio thread, sends a host edit, or changes a parameter that the processor uses. Coordinates stay inside the plugin and its tests. Nothing generates mouse or keyboard input.
12. **Function names** in `H/`, adapters and controller blocks avoid `begin, end, find, start, stop, open, close, apply, reset, process, update, send, publish`: `tools/lint-audio-thread-allocations.js` resolves an unknown call by its name alone. A hit is
    answered with another name, never with a baseline entry.
13. **ODR.** Before a new class or struct: `git grep -nE "(class|struct) <Name>" -- dsp plugins apps tests`. Plugin code lies in the plugin's own namespace, helper code in the helper's.
14. **C++ test files** follow `SE/tests/unit/presentation/`: `#if KRATE_PRESENTATION_API` around the file, the unity wrapper of `cmake/KrateTestUnity.cmake`, tags `[<p>][presentation]` plus `[ui]` and `[lifecycle]` where they fit. No case waits for a fixed time; one that costs more
    than 15 s is split by tab, never thinned out. Hidden cases have `[.]` and a tag of their own.
15. **Evidence scripts:** ES modules for Node 24, built-ins only (and the application's modules through `loadApp`), nothing runs on import, no stdin, no socket. Each exports its pure functions and `main(argv, seams)`. Exit 0 = passed, 1 = a check failed or a judgement is open,
    2 = usage or a failed precondition with nothing started. The last line names the check. Tests: `fs.mkdtempSync`, that folder deleted by its full name.
16. **Scratch** is a new folder of the task's own below `F:/tmp/krate-demo-phase19/`, deleted by its full name. No wildcard delete, no delete of a file the task did not create. `node tools/clean-test-output.js --apply` never runs.
17. **Private data.** No committed file holds a user name, a machine name, or an absolute path of a user folder or a demo project. Voice files are AI-generated: a text says "the voice files".
18. **No AI inside:** no model, speech or MCP dependency, and no network call. **Zero warnings** in every compiler, eslint, tsc and clang-tidy run.

### Lanes (referenced by every task)

- **ORCH**, from `apps/krate-demo`: `npm run typecheck`, `npm run lint`, `npm test`, `npm run test:contracts`, `npm run check:no-ai`, `npm run check:plugin-names`; `node --test apps/krate-demo/host/tests/*.test.mjs` when the host changed.
- **NATIVE:** capped build of the reached test programs, host and fixture in the ON tree, 0 warnings (`tools/check-build-warnings.js`), then through the profile wrapper
  `node tools/run-gate.js --share 4 --bin build/krate-demo-probes/bin/Release --filter "<filter>" <exe> ...`. After a helper or probe change the suites of Profundum and Seraphis run with `[presentation]` only, plus `~[.]~[long]` and the timing exclusions.
- **TOOLING:** the lints and clang-tidy that a task names.
- **EVID**, run by the task itself from the repository root: `node --check <script>` and `node --test <its .test.mjs>`; all: `node --test "specs/krate-demo-phase19/evidence/*.test.mjs"`.
- **Main loop or user only:** O19, B19, M19, R19, A19, S19, CI. T144 registers them.

### Corrections to the plan made in this list (binding; every assertion of plan section 7 is kept)

1. **The four plugins without a ruling are written side by side and bound one after another.** Plan 8.6 runs them in a row. The files are disjoint, so tables, adapters, tests and sidecars go into one [P] group (G8), and building and binding stay serial (G9), Gradus first. Each
   slice keeps its own closing task (SC-035).
2. **Vorago comes after the other four** (DS1 has it first). A late yes then costs no rerun of other groups, and nothing can depend on it by accident.
3. **The lanes are met at two stops** (T150, T170), not at two per plugin: one series of B19 and M19, one desktop session for R19. `EV/held.md` keeps the slices independent.
4. **A stop task is repeated, not unblocked** (dispatch instructions). Plan 8.6 lets the later tasks look again; they do that as well.
5. **`off-tree.mjs` is a main-loop lane, "O19",** as O17 in Phase 17: it makes ten builds from emptied object folders and full suites, far over five minutes. It proves SC-017 (OFF half), SC-018 and SC-022 (a). The named cases of SC-017 in the ON tree are run by the binding tasks.
6. **The conformance test file and the baseline entry are the binding task's.** `lint-plugin-presentation.js` reports `stale-entry` as soon as a listed plugin calls the probe, so both change in one step (FR-008). Until then the file is a placeholder without the call.
7. **Shared vitest checks.** `tests/helpers/{sidecar-checks,example-checks}.ts` hold the assertions of SC-031 and SC-013 once; each plugin's test gives its data and literals.
8. **The compiled walkthrough has a test file of its own,** `tests/unit/authoring-walkthrough-<p>.test.ts`, so that the examples and the smoke demo can be written at the same time.
9. **The parameter list of each plugin is committed as data,** `EV/projects/<p>/parameter-list.json`, written by the hidden case `<P>_WriteParameterList`. Identifier review, texts and sidecar all read this one file.
10. **`HelperViewRoster` gets two more allowed bases,** `ViewContainerListenerAdapter` and `ViewListenerAdapter`, for `ViewWatch`. It is a widened list with a row in `EV/test-edits.md`; the case still refuses every other class.
11. **At run time a missing `start` argument means `'defaults'`, and `visibleIn` without values judges no condition.** The types demand the first. Phase 16's evidence scripts (`trial-rules.mjs`) call both functions the old way and stay unchanged.
12. **The review of a sidecar is a task of its own,** done by another agent than the one that wrote it.
13. **`start_state_test.cpp` and the parameter cases are listed inside `if(KRATE_PRESENTATION_API)`,** so the OFF tree compiles what it compiled at the base.

### Expected reds, by gate

| After | Red and expected | Anything else red |
|---|---|---|
| G1 to G4 | none | a defect |
| G5 | by assertion, in programs that compile: the new cases of T040, T041 (`shared_tests`), T042 (`krate_demo_fixture_tests`) and T043 (`krate_demo_host_tests`, and the planted-lock case of `host-source-rules.test.mjs` only if it needs `output_params.cpp`'s code) | a defect; also every compile error |
| G6, G7 | none | a defect |
| G8 | in `gradus_tests`, `innexus_tests`, `membrum_tests`, `ruinae_tests` only: compile errors and red `[presentation]` cases **in the files of T090 to T108**; and `metadata-ruinae-sidecar.test.ts` (T108's presets are not merged yet). The gate fixes nothing there; G9 does | a defect |
| G9 | none for the plugin whose task has run | a defect |
| G10 | none | a defect |
| G11 | the same as G8, for `vorago_tests` and the files of T130 to T132 | a defect |
| G12 to G17 | none | a defect |

### Dependency overview

```
G1       T001 base check, exceptions, phase base                                         (planned stop)
G2  [P]  T010 test profile · T011 lane helpers
G3       T020 helper surface → T021 probe surface, parameter reader → T022 host surface → T023 metadata schemas
         → T024 run configuration, log, report, protocol → T025 host adapter surface → T026 validator surface
G4       T030 Gradus · T031 Innexus · T032 Membrum · T033 Ruinae: scaffold and parameter numbers       (stop if a number differs)
G5  [P]  reds: T040 T041 helper · T042 fixture negatives · T043 host
         TypeScript: T044 families · T045 conditions, sampling · T046 values · T047 view model · T048 catalog · T049 start files · T050 adapter · T051 start state
         T052 Innexus start state · T053 vitest checks
         scripts: T054 O19 · T055 B19 · T056 A19 · T057 M19 · T058 R19 · T059 S19 · T060 unchanged, source-off · T061 check · T062 data
         T063 to T066 identifier reviews
G6  [P]  T070 table · T071 watcher, bindings · T072 provider · T073 walker · T074 sweep · T075 session · T076 output list · T077 host loop
G7       T080 generator → T081 validator and texts → T082 engine conditions → T083 engine start preset → T084 unknown start and texts → T085 session proof
G8  [P]  Gradus T090..T093 · Innexus T094..T097 · Membrum T098..T101 · Ruinae T102..T108 · T109 guide and contract text
G9       T110 Gradus → T111 Innexus → T112 Membrum → T113, T114 Ruinae: bind, make green
G10      T120 Vorago scaffold, numbers → T121 Vorago identifier review                   (only with the yes)
G11 [P]  T130..T133 Vorago written · T134..T137 sidecar reviews · T138 CLAUDE.md, roadmap
G12      T140 Vorago green → T141 its sidecar review → T142 CI job → T143 Vorago leg, CLAUDE.md → T144 lanes.md → T145 slice 0 closed
G13      T150 look for O19, B19, M19                                                     (planned stop)
         --- main loop: commit; O19; per plugin B19, M19, corrections, M19 --snapshot; commit; resume ---
G14 [P]  T160..T169 examples and smoke demo, two tasks per plugin
G15      T170 look for R19                                                               (planned stop)
         --- main loop: commit; R19 per plugin with the user, judgement; commit; resume ---
G16 [P]  T180..T184 closing task per plugin slice
G17      T190 exceptions and statements → T191 closing checks
         --- main loop: commit; A19, S19; the user: CI ---
```

### SC → task map

| SC | Test or red case | Implemented by | Proven by |
|---|---|---|---|
| SC-001 | T110 to T113, T140 | T073, T074, the plugin's G8 or G11 tasks | NATIVE |
| SC-002 | the lint | T110 to T113, T140 | TOOLING |
| SC-003 | T092, T096, T100, T106, T132 | tables | NATIVE |
| SC-004 | T092 | T072, T090, T091 | NATIVE |
| SC-005 | T040, T041; T096 (late condition) | T070 to T072 | NATIVE |
| SC-006 | T106 | T105, T114 | NATIVE |
| SC-007 | T092, T096, T100, T106 | the sidecar tasks, T110 to T114 | NATIVE |
| SC-008 | T096, T100, T106 | T095, T099, T105 | NATIVE |
| SC-009 | T041, T092, T100, T106 | T071, T072 | lane A19 |
| SC-010 | schema test files; T061 | T063 to T066, T121 | NATIVE, EVID |
| SC-011 | T045 to T047, T080 to T082, T084 | the same | ORCH |
| SC-012 | T023, T024; T060 | the same | ORCH, EVID |
| SC-013 | T081, T084; T160 to T169 | the same | ORCH |
| SC-014 | T043 | T076, T077 | NATIVE, ORCH |
| SC-015 | T057 (rules); `metadata-<p>.test.ts` | sidecar tasks | lane M19 |
| SC-016 | T058 (rules) | walkthrough tasks | lane R19 |
| SC-017 | existing cases | rule 1 | T110 to T114, T140 (ON); lane O19 (OFF) |
| SC-018 | T054 (rules) | rule 1 | lane O19 |
| SC-019 | T060 | rule 1 | T191 |
| SC-020 | T055 (rules) | T144 | lane B19 |
| SC-021 | T059 (rules) | rule 1 | lane S19 |
| SC-022 | T054, T055 (rules) | every task | gates and T191 (clang-tidy); lanes O19, B19 |
| SC-023 | the lints | every task | T145, T191 |
| SC-024 | existing cases | T070 to T074 | gates of G6 and G9 |
| SC-025 | T061 | T190 | T191 |
| SC-026 | T109 | T109 | EVID |
| SC-027 | none possible | T142, T143 | PENDING-CI |
| SC-028 | T010 | T010 | EVID |
| SC-029 | T049 to T051, T083, T084 | the same | ORCH |
| SC-030 | T043, T052 | T077, T052 | NATIVE |
| SC-031 | sidecar tasks, T160 to T169 | the same | ORCH |
| SC-032 | T044, T048, T080, T081 | the same | ORCH |
| SC-033 | T045, T080, T081 | the same | ORCH, lane M19 |
| SC-034, SC-035 | T061 | T001, T120, closing tasks | T191 |

**FR → task.** FR-001, 002: G4, G8, G10, G11. FR-003: T073, schema tests. FR-004: T063 to T066, T121. FR-005: G9, T140. FR-006: tables, T061. FR-007: T074, G9. FR-008: T110 to T113, T140. FR-009: T075, T010. FR-010: T130, T131. FR-011: T090, T091. FR-012: T094, T095. FR-013: T098, T099.
FR-014: T103 to T105. FR-015, 016: T040, T072. FR-017, 018: T041, T071, T072. FR-019 to 022: T070 to T072. FR-023: T040, T041. FR-024: T042, T073, T074. FR-025: T020, T070 to T074. FR-026: T023, T044. FR-027: T045, T080. FR-028: T048. FR-029: T046, T047, T081, T084.
FR-030: T082. FR-031: T081, T084. FR-032: T060, T083. FR-033: T022, T076, T077. FR-034, 035: lane R19. FR-036: sidecar tasks, T062. FR-037: T024, T025, T049 to T051, T077, T083. FR-038 to 041: T093, T097, T101, T107, T108, T133 to T137, T141. FR-042: T057, T062, T150. FR-043 to 045: T160 to T169.
FR-046, 047: T001, T190. FR-048: rule 1, T060. FR-049: T055, T142. FR-050: T142, T143. FR-051: T010. FR-052: T109, T138, T143. FR-053: T190. FR-054 to 057: T044, T048, T080, T081, T093, T101, T107. FR-058: T045, T080, T081. FR-059: T120, rule 2. FR-060: T145, T180 to T184. FR-061: T001.

---

# Slice 0: shared work

## G1 — Start (sequential)

### T001 — Base check, phase base, list of exceptions

**Files:** new `EV/records/start.md`, `EV/base-check.md`, `EV/exceptions.md`, `EV/test-edits.md`; `specs/krate-demo-phase19/spec.md` (one table row); `.gitattributes`. **Proves:** FR-061, FR-046's start, SC-035's first sentence. **Text:** plan 0.1, 0.2, 3.13 last paragraph, 8.5.

1. Look, and run no build and no test:
   - the roadmap at HEAD says that Phase 18 is complete;
   - Phases 25, 22 and 23 have a `compliance.md` and a roadmap status that says built or complete;
   - `build/krate-demo-probes/CMakeCache.txt`, when it is there, has `KRATE_PRESENTATION_API` ON and both install switches OFF. A missing tree is no stop: the workflow configures it.
2. **One phase missing: return `blocked`** (a planned stop), name it, write no file.
3. `base-check.md`, one table per phase (25, 22, 23): `| What this phase relies on | FR or plan section | What the phase changed | Where it is now (file and name) | Contradiction |`. **Row 1 of Phase 25:** its early return in `flushStoppedLive` against the flag of plan 3.13. Then at least: protocol and
   host version, `host.ready` members, the adapter interface, `resolveSegment` and its callers, the baseline capture of `openSession`, highlight styles and overlays of the helper, `ViewState`, the probe's checks, the schema version and demo types of the demo file, `rules.ts`, `tables.ts`,
   catalog, `complete.ts`, `build-pack.ts`, `demo-ci.yml` job `native-windows`, the schema revisions of Profundum and Seraphis.
   - Read what is in the tree, not what those plans say. A name in this file or the plan that does not exist any more gets its present name here. Later tasks read this file first.
   - A finding that contradicts an FR: return `blocked` with the question.
4. In the spec's section "Contracts", row "Host protocol", the last cell says instead: the capability `stateCaptureFlush` in `host.ready`; an older host has no such member and is refused before a recording (plan 0.2, 10). Nothing else in the spec changes.
5. `exceptions.md`: `| ID | Plugin | What differs | Where it showed | Resolution | Files | Evidence | Status |`, one row for E1 to E20 of the spec and E21 of plan 0.2 (6). Resolution is `data`, `contract`, `accepted` or `deferred`; Status is `open` or `resolved`. E10, E13 and E14 carry their reason and the
   phase or decision that takes them up. E12: `contract`, or `deferred` without a yes.
6. `test-edits.md`: heading, the rule of rule 8, the empty table.
7. `.gitattributes`: a comment line and `specs/krate-demo-phase19/evidence/projects/** -text`.
8. `start.md`: the findings of step 1; exactly one line `## Phase base: <40 hex>` with `git rev-parse HEAD`; the changed and untracked files of `git status --porcelain` by name, which stay untouched; whether `EV/vorago-ruling.md` holds a yes.

**Gate:** none.

---

## G2 — Profile and lane helpers [P]

### T010 [P] — The profile wrapper for seven plugins

**Files:** new `EV/test-profile.mjs`, `EV/test-profile.test.mjs`. **Proves:** SC-028, FR-051. **Text:** plan 3.16; model `P17/test-profile.mjs` with its test.

**Test first.** Seven seeds are written: Profundum, Seraphis, Vorago, Gradus, Innexus, Membrum, Ruinae. For **each** of the seven: a run whose command changes one byte of that seed, and one whose command removes it, exits 1 with a last line `GATE RED settings: <plugin>`. An unchanged run gives the command's own exit code. No command, or
one that cannot be started: exit 2. The environment of the child has `APPDATA`, `LOCALAPPDATA` and `USERPROFILE` in the fresh folder, in any spelling of the names. The profile folder is deleted by its full name.

**Implement** as the model, with the seven names and `ROOT = 'F:/tmp/krate-demo-phase19'`. The older wrapper stays as it is.

**Gate:** EVID.

### T011 [P] — Shared lane helpers

**Files:** new `EV/lane-common.mjs`, `EV/lane-common.test.mjs`. **Text:** plan 3.16 first row, 4.3; model `P18/lane-common.mjs`.

**Test first:** `phaseBase19(text)` accepts exactly one `## Phase base: <40 hex>` line and refuses none, two and a short hash. `readLaneData19(file)` accepts the document of plan 4.3 and refuses by name: another `schemaVersion`, an unknown member, a missing `note`, a `prepareParameters` entry without
`parameterId` or `value`, a value outside 0 to 1, an absolute path. `PLUGINS_19` lists the five folders, and `plugins19(ruling)` leaves out Vorago unless the ruling text holds a yes with a date. `readRuling(file)`: no file and "no" both give `false`; a yes needs a quotation and a date.

**Implement.** Re-export Phase 17's and 18's helpers; add `SCRATCH_19`, `phaseBase19`, `readLaneData19`, `PLUGINS_19`, `plugins19`, `readRuling`, `readHeld` (the table of `EV/held.md`; no file = none). These are the only places that know the names of files and plugins.

**Gate:** EVID.

---

## G3 — Shared surface (sequential)

This group writes every shared line of slice 0: headers, source lists, schemas, types and compiling placeholders with **today's behaviour**. Afterwards the headers and signatures are **frozen**. A later task may add private members to a header of its own module only.

### T020 — Helper: headers, source lists, test window, made-up editor

**Files:** `H/presentation_element_table.{h,cpp}`, `H/presentation_editor_adapter.h`, `H/presentation_bindings.{h,cpp}`, `H/presentation_provider.{h,cpp}`; new `H/presentation_view_watch.{h,cpp}`; `plugins/shared/CMakeLists.txt`; `ST/CMakeLists.txt`, `ST/presentation_helper_editor.{h,cpp}`, `ST/test_presentation_helper.cpp`
(HelperViewRoster only); new, almost empty: `ST/test_presentation_helper_{scroll,rebuild,popups,tabs}.cpp`; new `TH/presentation_test_window.{h,cpp}`; `EV/test-edits.md`. **Proves:** FR-025 (unchanged). **Text:** plan 3.1 to 3.5, 8.2.

The proof is that every present case stays green and that the listings of Profundum, Seraphis and the fixture stay byte-equal.

1. `presentation_element_table.h` exactly as plan 3.1: the new `RectSource` values, `TemplateChoice`, `RebuiltTemplate`, the five row members **after** the present ones, `ElementTable::templates`, `ElementModel::canBeHidden`, `scrollContainerAround`, the six new `TableRule` values appended, and
   `actionsOfRow(const ElementModel&, std::size_t row)`. The placeholders: `canBeHidden` false, `scrollContainerAround` empty, `actionsOfRow` gives today's list, no new refusal is raised.
2. `presentation_editor_adapter.h` as plan 3.2, with its default bodies.
3. `presentation_view_watch.h` as plan 3.3. The placeholder `.cpp` listens to nothing; `takeRebuilt()` is false. `presentation_bindings.h`: `rebindRows(frame, model)`, `containerIsSettled(view)` (placeholder: true). `presentation_provider.h`: `PendingWork` with its four kinds in place of `PendingOpen`; only
   `MenuDrawn` is used, with today's behaviour.
4. `TH/presentation_test_window.{h,cpp}` after `SE/tests/unit/presentation/presentation_test_window.{h,cpp}`: `NeverShownParentWindow`, `pumpUntil`, `CoInitializeEx` before `main()`. `windows.h` in the `.cpp` only, an opaque `void*` in the header, no unity wrapper.
5. `MadeUpEditor` gains `openOn(NeverShownParentWindow&)`, a scroll view that scrolls on both axes, a switch container with two templates of which one holds a second switch container, a sliding view, a dropdown, a custom strip view and two views for two popups (plan 3.5). The older cases do not see them:
   the new parts come only with a constructor option.
6. CMake: `presentation_view_watch.cpp` in `krate_presentation_helper`, `vstgui_uidescription` as a PRIVATE link; the four test files, the window file and `vstgui_uidescription` in the `if(KRATE_PRESENTATION_API)` block of `ST/CMakeLists.txt`.
7. `HelperViewRoster` allows the two listener adapters (correction 10), with its row in `test-edits.md`.

**Verify:** capped build of `shared_tests`, `krate_demo_fixture_tests`, `profundum_tests`, `seraphis_tests`, 0 warnings; their `[presentation]` cases green, and as many as before. **Gate:** NATIVE.

### T021 — Probe: hooks, names, ways to show; the parameter reader

**Files:** `TH/presentation_conformance_{run,interface,schema}.h`, `TH/presentation_frame_walker.h` (declarations and names only); new `TH/parameter_list.h`; `EV/test-edits.md`; `fixture-plugin/tests/fixture_conformance_support.{h,cpp}`. **Text:** plan 3.6, 3.12, 3.7.

1. In `PresentationConformanceHooks`: `satisfyCondition`, `pageSwitches`, `isHiddenAndNotAutomatable`, word for word as plan 3.6. In `kConformanceChecks`: `conditions.not_shown`, `conditions.shown`, `scroll.fraction`, `audio.page_switches`, each with its "due when" of the plan's table. While its body is missing, a new check
   reports nothing and is not listed as run, **except** in the fixture's "every check has a negative" case, whose expectation is adjusted in T042 (the names stand there as pending, with a comment that T042 removes).
2. `ShownAs::PartOfView` and `ShownAs::DropdownEntry` in the walker; nothing gives them yet.
3. `TH/parameter_list.h`: `readParameterList(Steinberg::Vst::IEditController&)` gives ID, title, short title, unit, flags, step count, default and, for a list or stepped parameter, the value names from `getParamStringByValue`, as `host/src/parameter_dump.cpp` reads them; `writeParameterList(list, path)` writes JSON,
   sorted by ID, two spaces, LF; `countFamily(list, predicate)`. No Win32 header, no plugin header, no JSON library needed by an includer that only counts.
4. The fixture's support file sets no new hook, so all present cases stay as they are.

**Verify:** build and `[presentation]` cases of the fixture, Profundum and Seraphis green. **Gate:** NATIVE.

### T022 — Host: headers and source lists

**Files:** new `host/src/output_params.h`, `host/src/output_params.cpp` (placeholder); `host/src/{process_loop,host_methods}.{h,cpp}` (signatures only); `host/CMakeLists.txt`, `host/tests/CMakeLists.txt`; new, almost empty `host/tests/{output_params_test,state_flush_test}.cpp`; `host/tests/host-source-rules.test.mjs`; `host/tests/test_double_plugin.{h,cpp}`,
`host/tests/host_test_support.{h,cpp}`. **Text:** plan 3.13, 8.2.

1. `output_params.h` exactly as plan 3.13: `LastValueChanges` and `OutputParams`. The placeholder does nothing: `listForBlock()` gives `nullptr`, `hasWork()` is false.
2. `flushStoppedLive(bool evenWhenEmpty)` with every present caller passing `false`; `stateCapture(const json& params)`, which ignores its argument for now. **`stateCaptureFlush` is not announced yet:** T077 does that together with the behaviour.
3. `output_params.{h,cpp}` join `AUDIO_LOOP_FILES`. Test first: a planted allocation and a planted lock in a copy of such a file are both found.
4. The test double gets switches that are off by default: write a list of (parameter, offset, value) per block to the output list; hold back a background result until `process()`; count its calls with zero samples. The support file gets a way to hold the UI thread, if it has none.

**Verify:** build of host and its tests; `krate_demo_host_tests` green. **Gate:** NATIVE, ORCH (`host/tests/*.test.mjs`).

### T023 — Metadata and catalog: schemas, types, contract tests

**Files:** `contracts/plugin-metadata/{sidecar,authoring-view}.schema.json`, `contracts/plugin-metadata/plugin-metadata-contract.test.mjs`, `contracts/plugin-metadata/fixtures/**`; `contracts/catalog/{catalog.schema.json,catalog-contract.test.mjs}`, `contracts/catalog/fixtures/**`; `src/metadata/types.ts`; member declarations in `src/authoring/catalog.ts` and
`src/validator/tables.ts`; the list of refusal codes where `MetadataRefusal` is declared; placeholders `src/metadata/{families,condition-sampling}.ts`; `tests/unit/interfaces.test.ts`; `EV/test-edits.md`. **Proves:** SC-012 and SC-032 (contract halves), FR-026, FR-028, FR-054, FR-056, FR-058 (shapes). **Text:** plan 3.8, 4.1.

**Test first** (contract tests, in the form that Phase 18 used for `coveredElements`): for `shownWhile` in sidecar, authoring view, snapshot and catalog element; for `parameterFamilies` in the same places; for `mapsHiddenParameter` in the sidecar; for `presets[].conditionValues` in authoring view, snapshot and catalog:
the member absent, a small and a largest valid form; then each malformed form with its keyword and pointer: a missing required member, an unknown member, an empty array, too many entries, a repeated entry, an identifier in the wrong form, a pattern without `{instance}`, with it twice, 129 instances, 129 families, `mapsHiddenParameter: false`.
Every committed sidecar, snapshot and catalog of Profundum, Seraphis and the fixture still validates.

**Implement** the schema members with the limits of plan 4.1 (versions stay 1, every member optional), and the types `ShownWhile`, `ConditionValue`, `DemoParameterFamily`, `SidecarFamily`, `ExpandedParameter`. `families.ts` and `condition-sampling.ts` have the signatures of plan 3.8 and throw `not implemented`; nothing calls them yet.
The refusal codes of plan 3.8 join the list. `interfaces.test.ts` pins the new members.

**Gate:** ORCH.

### T024 — Run configuration, execution log, report, host protocol

**Files:** `contracts/execution/{run-configuration,execution-log,run-record}.schema.json` with tests and fixtures; `contracts/validation-report/**`; `contracts/host-protocol/{state-capture,host-ready,host-capabilities}.schema.json` with tests and fixtures; `src/engine/run-configuration.ts` (type `StartPreset`), `src/engine/{categories,errors}.ts`; `src/engine/execution-log.ts` and
`src/validator/types.ts` (member declarations); placeholders `src/engine/{start-preset,start-state}.ts`; `tests/unit/{interfaces,engine-api-types,engine-categories,engine-errors}.test.ts`; `EV/test-edits.md`. **Proves:** SC-012 (contract half), FR-037 (shapes). **Text:** plan 3.11, 4.1, 5.

**Test first.** Contract tests: `startPreset` with the fragment of plan 4.1: valid with and without `dependsOn`; refused: no `settleMs`, 60001, a negative number, an absolute path, a drive letter, a leading backslash, no `.vstpreset`, 65 files, a repeated file, an unknown member. The execution log's member with hashes, the new reasons in both lists, the
report's `startPreset: true` and its refusal of `false`; `state.capture` with `{}`, `{ "flush": true }`, `{ "flush": false }`, refused `"yes"` and an unknown member; `stateCaptureFlush` absent and `true`, refused `false`. `host-protocol.lock.json` is byte-equal.
`engine-errors.test.ts`: each new `PreconditionReason` (`start_preset_missing`, `_outside_project`, `_not_a_preset`, `_dependency_missing`, `_dependency_outside_project`, `start_preset_changed`, `host_flush_unsupported`, `start_state_unsettled`) has a fix text and is never retried; `start_state_unsettled` names `settleMs`, `host_flush_unsupported` says to build
the host again.

**Implement** schemas, types and texts. The two placeholder modules have the signatures of plan 3.11 and throw; nothing calls them. No behaviour changes.

**Gate:** ORCH.

### T025 — Host adapter: signatures and fakes

**Files:** `src/host/{types,errors,clock,index}.ts`, `src/host/adapter.ts` (signatures only), `src/engine/control.ts` (`abortSignal` declared, never aborted yet); `tests/helpers/{fake-host,fake-host-core,fake-engine-host,engine-run-context}.ts`; `tests/unit/host-api-types.test.ts`; `EV/test-edits.md`. **Text:** plan 3.11 (Adapter, Stopping a wait), 7.3.

**Test first:** `host-api-types.test.ts` pins `captureState(options?)`, `registerBaseline(state, settle?)`, `loadPresetFile(path)`, `resetToKnownState(options?)`, `waitFor`, `HostCapabilities.stateCaptureFlush`, `settle_aborted` in `HostErrorName`.

**Implement** the declarations. The real adapter throws `HostAdapterError('unsupported')` for the new uses; without them it does what it does today, and `captureState()` sends `{}`. The fakes record `loadPresetFile`, `flush`, `settle` and `signal` in their list of calls, announce `stateCaptureFlush` unless a case leaves it out, and can be given a
state per capture. A list of calls without the new uses is unchanged, so no present expectation moves.

**Gate:** ORCH.

### T026 — Validator: signatures

**Files:** `src/validator/{timeline,gate,semantic,semantic-input,presentation-state,presentation-walk,semantic-host}.ts` (types and parameters only); placeholder `src/validator/condition-values.ts`; `src/engine/{compile,narration-plan,segment}.ts` (the fifth argument; type of `mayEndHighlights`); the test callers of `resolveSegment`: `tests/helpers/narration-project.ts` and the unit tests
that `git grep -l resolveSegment -- apps/krate-demo/tests` lists; `tests/unit/interfaces.test.ts`; `EV/test-edits.md`. **Text:** plan 3.10.

**Implement.**
- `SegmentStart` and the fifth parameter of `resolveSegment`. Only the value `'unknown'` changes anything, so a missing argument at run time means the defaults (correction 11). With `'unknown'` the map of known values starts empty. **Test first**, in `timeline.test.ts`: a ramp on an untouched parameter has the catalog's default as its start with `'defaults'` and no known
  start with `'unknown'`.
- `ValidationContext.startPreset?`, `ValidatedDemo.segmentStart`. The gate always sets `'defaults'` until T084. Every caller in `src/` passes `'defaults'` or the validated demo's member. `authoring-examples-seraphis.test.ts` hands `trial-rules.mjs` the function as it is.
- `indexSchema(schema, coveredElements = [], conditions: readonly ShownWhile[] = [])`; `PresentationIndex.conditionsOf(id)` (placeholder: `[]`); `visibleIn(index, view, id, values?)` with the fourth result of plan 3.10; `WalkInput.conditionValues?`; `WalkProblem.need` gains `'set_parameter'` with `parameterId`, `values`, `isUnknown`; the message function of
  `semantic-host.ts` handles it, so that `tsc` is green.
- `condition-values.ts` with the signature of plan 3.10, throwing. `CompiledAction.mayEndHighlights?: readonly string[]`, never written yet.

Every present result stays the same. **Gate:** ORCH.

---

## G4 — Plugin scaffolds and parameter numbers (sequential)

**Part of each task of this group.** Text: plan 3.12, 3.14 (common table), 8.2, 9; model: Seraphis's `CMakeLists.txt`, `tests/CMakeLists.txt` and controller block.

1. `plugins/<p>/CMakeLists.txt`, in `if(KRATE_PRESENTATION_API)`: `target_sources(<p>_core PRIVATE ...)` with **every** source name of the plugin's G8 tasks, `target_link_libraries(<p>_core PUBLIC krate_presentation_helper)`.
2. `plugins/<p>/tests/CMakeLists.txt`, in one such block before `krate_test_pch`: all test files of the plugin's G8 tasks and `parameter_numbers_test.cpp`, `tests/test_helpers/presentation_test_window.cpp`, `nlohmann_json::nlohmann_json`, the definitions `<P>_TEST_DATA_DIR` and the path of the plugin's `demo` folder.
3. Compiling placeholders for all of them, each inside `#if KRATE_PRESENTATION_API`. `presentation_schema.cpp` gives the smallest table that `checkElementTable` accepts: one region bound to one view of the editor. `presentation_conformance_test.cpp` holds a comment and **no call** of the probe (correction 6).
4. The controller, inside the option only: the service member, the interface macro, attach in `didOpen`, detach in `willClose`, shutdown in `terminate`, and an accessor for the tests in the form of Seraphis's.
5. **Test first:** `parameter_numbers_test.cpp` with `<P>_ParameterNumbers` (tags `[<p>][presentation]`) against the literals of plan 3.12: registered; hidden; hidden and read-only; the instances of each family; and the hidden case `<P>_WriteParameterList` (`[.][parameter-list]`), which fails with one line when `KRATE_DEMO_PARAMETER_LIST` is not set. The controller is made
   in process with redirected settings; no editor opens.
6. Capped build of `<p>_tests`; run `<P>_ParameterNumbers` through the profile wrapper; run `<P>_WriteParameterList` by name into `EV/projects/<p>/parameter-list.json`.
7. **A number that differs: return `blocked`** with the difference and the code that explains it. The table of plan 3.12 is then corrected by the main loop.
8. With the option OFF nothing new is compiled; `node tools/lint-presentation-api-guard.js`, `lint-plugin-editor-baseline.js` and `lint-audio-thread-allocations.js` exit 0; `lint-plugin-presentation.js` still exits 0 with the plugin on its list.

**Gate:** NATIVE for the whole group.

### T030 — Gradus

**Files:** `plugins/gradus/CMakeLists.txt`, `plugins/gradus/tests/CMakeLists.txt`, `plugins/gradus/src/controller/controller.{h,cpp}`; new placeholders `plugins/gradus/src/controller/{presentation_schema.h,presentation_schema.cpp,presentation_parameter_texts.h}`, `plugins/gradus/src/ui/presentation_adapter.{h,cpp}`; new
`plugins/gradus/tests/unit/presentation/{parameter_numbers,presentation_schema,presentation_views,presentation_scroll,presentation_conditions,presentation_conformance}_test.cpp`, `plugins/gradus/tests/unit/presentation/presentation_support.{h,cpp}`; new `EV/projects/gradus/parameter-list.json`.

Gradus's controller has no interface block today; its ON build gets the whole macro set. Numbers: 728, 329, eight hidden read-only playheads and 3811, 18 step families of 32 (320 hidden, 256 visible) and 49 Markov cells. 3740 is read-only and not hidden.

### T031 — Innexus

**Files:** `plugins/innexus/CMakeLists.txt`, `plugins/innexus/tests/CMakeLists.txt`, `plugins/innexus/src/controller/controller.{h,cpp}`; new placeholders `plugins/innexus/src/controller/{presentation_schema.h,presentation_schema.cpp,presentation_parameter_texts.h,presentation_adapter.h,presentation_adapter.cpp}`; new
`plugins/innexus/tests/unit/presentation/{parameter_numbers,presentation_schema,presentation_views,presentation_popups,presentation_conditions,presentation_conformance}_test.cpp`, `presentation_support.{h,cpp}` there; new `plugins/innexus/tests/unit/processor/start_state_test.cpp` (placeholder, listed in the same option block); new `EV/projects/innexus/parameter-list.json`.

The adapter lies in `src/controller/`: Innexus has no `src/ui/`. Numbers: 90 registered, 0 hidden, no family.

### T032 — Membrum

**Files:** `plugins/membrum/CMakeLists.txt`, `plugins/membrum/tests/CMakeLists.txt`, `plugins/membrum/src/controller/controller.{h,cpp}`; new placeholders `plugins/membrum/src/controller/{presentation_schema.h,presentation_schema.cpp,presentation_parameter_texts.h}`, `plugins/membrum/src/ui/presentation_adapter.{h,cpp}`; new
`plugins/membrum/tests/unit/presentation/{parameter_numbers,presentation_schema,presentation_views,presentation_popups,presentation_conditions,presentation_conformance}_test.cpp`, `presentation_support.{h,cpp}` there; new `EV/projects/membrum/parameter-list.json`.

`membrum_core` is written by hand, not by `krate_plugin_core`. Numbers: 2319, 71, 70 families of 32 with ID = 1000 + 128 × pad + offset, nine singles with Selected Pad.

### T033 — Ruinae

**Files:** `plugins/ruinae/CMakeLists.txt`, `plugins/ruinae/tests/CMakeLists.txt`, `plugins/ruinae/src/controller/controller.{h,cpp}`; new placeholders `plugins/ruinae/src/controller/{presentation_schema.h,presentation_schema.cpp,presentation_parameter_texts.h,presentation_rows_sound.h,presentation_rows_mod.h,presentation_rows_fx.h,presentation_rows_seq.h,presentation_adapter.h,presentation_adapter.cpp}`; new
`plugins/ruinae/tests/unit/presentation/{parameter_numbers,presentation_schema,presentation_views,presentation_popups,presentation_conditions,presentation_conformance}_test.cpp`, `presentation_support.{h,cpp}` there; new `EV/projects/ruinae/parameter-list.json`.

The block in `controller.h` also has the small accessor for drawer and overlay state (plan 3.14, last item of Ruinae). Numbers: 819, 360, 28 hidden read-only, nine step families of 32, seven matrix families of 8, and the hidden ones that are not mapped.

---

## G5 — Red cases, independent modules, scripts, reviews [P]

### T040 [P] — Helper cases: scrolling, parts of views, kinds of tabs (red)

**Files:** `ST/test_presentation_helper_scroll.cpp`, `ST/test_presentation_helper_tabs.cpp`. **Proves:** SC-005, FR-015, FR-016, FR-019, FR-020, FR-022. **Text:** plan 3.1, 3.2, 3.4 (`scroll_to`, `scrollFraction`, reset), 7.1 row 005.

Tags `[shared][presentation][helper]`, on the made-up editor of T020.
- `Shared_PresentationHelper_ScrollTo`: both axes, from start and end; already in view: nothing moves and the operation completes; higher than the visible part: its top shows; an element some views deep; `completed` only after the offset was read back.
- `_ScrollFraction`: 0, 1 and between on both axes, equal to the live offset within 0.001; an axis that cannot scroll gives 0 and never -0; a person's scrolling is in the next drain; a reset gives 0.
- `_ScrollClipping`: a highlight is drawn on the visible part only; scrolled out: `element_not_shown` for `highlight` and `show_tooltip`.
- `_PartOfView`: the rectangle comes from the adapter and moves with the view; an empty one is `element_not_shown`.
- `_TabKinds`: tabs on a custom strip; dropdown entries: `select` works, `highlight` is `unsupported_action`, no tooltip, no rectangle; a pair under two tabs: exactly the one under the selected tab is visible.
- `_ActionsOfRow`: `scroll_to` only below a scroll container, only `select` for an entry.
- `_TableRules`: one table for each of `TemplateUnknown`, `PartWithoutView`, `DropdownEntryInvalid`, `PairInvalid`, `FramePopupInvalid`, `ScrollWithoutContainer`, with every way the plan's table names, and the smallest table that each rule accepts.

**Gate:** NATIVE (red by assertion).

### T041 [P] — Helper cases: rebuilt views, fades, popups, the grace (red)

**Files:** `ST/test_presentation_helper_rebuild.cpp`, `ST/test_presentation_helper_popups.cpp`. **Proves:** SC-005, FR-017, FR-018, FR-020, FR-021. **Text:** plan 3.3, 3.4, 3.5, 7.1 row 005.

- `Shared_PresentationHelper_Rebuild`, one section per way: a parameter, a preset, a click, the end of a fade. Each time the bound view is destroyed, its highlight, tooltip and open menu end and the state event says so, the next request is answered on the new view, and the highlight does not come back.
- `_RebuildNested`: outer container, then inner one; the inner row binds again both times.
- `_RebuildStorm` (`[lifecycle]`): 200 rounds with requests arriving and the editor closed in between.
- `_Fade`: on the opened frame; **first assert that the container has two children while it moves**; `select` is `pending` and then `completed`; a request for an element on the fading page waits; its `timeoutMs` ends it; closing gives `editor_closed`.
- `_FramePopups`: three popups by name; opening one closes the other and waits for its slide; a sliding one is `pending` until `Open`; a person's closing is reported; a menu counts as a popup; a reset closes all.
- `_Grace`, on the injected clock: a marked row that shows within 100 ms completes; one that stays hidden is `pending` until the grace is over and then ends with `element_not_shown`; an unmarked row is answered in the same tick; a hidden tab above gives `element_unavailable` at once; an unmarked row without a view gives `view_not_bound`.

**Gate:** NATIVE (red by assertion).

### T042 [P] — Fixture negatives for the new checks (red)

**Files:** `fixture-plugin/tests/fixture_conformance_negatives_{schema,behaviour,threading,hooks}_test.cpp`, `fixture-plugin/tests/fixture_conformance_support.{h,cpp}`. **Proves:** FR-024, SC-001's seeded negatives. **Text:** plan 3.6.

One negative per new check name, made by the hooks of the test and not by the fixture's code: a conditional element with another answer than `element_not_shown`; one that does not serve its actions while its condition holds; a fraction of 1.5 and one that is not 0 after a reset; a listed page switch that is not hidden, and one that can be automated.
Two more for the walk: a view without an element that is there only while a condition holds, and a conditional element whose view never appears. One positive: with a correct `satisfyCondition` the probe has 0 findings and lists the condition checks as run; values that the hook changed are back before `audio.parameters` compares.
The pending mark of T021 goes, so "every check has a negative" is asked of the new names too.

**Gate:** NATIVE (red by assertion).

### T043 [P] — Host cases: output parameters and flush (red)

**Files:** `host/tests/{output_params_test,state_flush_test,alloc_test}.cpp`. **Proves:** SC-014, SC-030 (host half), FR-033, FR-037. **Text:** plan 3.13, spec SC-014, SC-030.

- `output_params_test.cpp`: several values per block, the last wins; the values reach the controller on the UI thread; a parameter that the plugin did not list is ignored; a held UI thread: the audio goes on and the newest value arrives; no `performEdit`; two scripted sessions, writing and not writing, give equal lists of messages without the times. **The
  two order rules, each a case of its own:** the host sets 1 and the double writes 0 in the same block: the controller ends at 0; the UI is held, the double writes 0, the host sets 1 in a later block: the controller ends at 1. The last drain after a run takes what is left.
- `state_flush_test.cpp`: with `flush` the capture has the background result, without it not; `flush` while processing runs changes nothing; it works when no value is waiting **and** when all were flushed before (row 1 of `base-check.md`); a value that goes back in the flush reaches the controller; a non-boolean is refused like any other wrong parameter;
  `host.ready` announces `stateCaptureFlush`.
- `alloc_test.cpp`: 1000 blocks with output values, 0 allocations on the audio thread, with the existing detector.

**Gate:** NATIVE (red by assertion).

### T044 [P] — Parameter families and the hidden opt-in

**Files:** `src/metadata/{families,join,drift,references,diff,sidecar}.ts`; new `tests/unit/metadata-families.test.ts`, `tests/helpers/family-fixtures.ts`. **Proves:** SC-032 (generator half), FR-054 to FR-056. **Text:** plan 3.8.

**Test first**, on the invented plugin, one case each: a family of three expands to three instances with pattern IDs; each refusal by its code: `family_instances_differ` for each of type, step count, value names, unit, display format, automatability, read-only flag, naming family, instance and fact; `family_id_duplicate` for both of its ways; `hidden_parameter_mapped`
without the opt-in; `hidden_opt_in_not_needed` on a visible and on a read-only parameter; a dump entry mapped twice, by a single entry and by an instance; one that no one maps. Drift is reported per instance. `diff` names a changed instance. A hidden entry with the opt-in is in the joined list. A sidecar without the new members gives the same objects and the same
`contentHash` as before (pin the hashes of the committed sidecars). Reordered entries leave the hash equal.

**Implement** `expandFamilies` and `sharedFacts`; the four modules work on the expanded list. `sidecar.ts` puts `shownWhile` and `parameterFamilies` into its canonical order and keeps an absent member absent.

**Gate:** ORCH.

### T045 [P] — Condition checks and the sampling of presets

**Files:** `src/metadata/{presentation-check,condition-sampling}.ts`; new `tests/unit/{metadata-conditions,metadata-condition-sampling}.test.ts`. **Proves:** SC-011 (refusals), SC-033 (generator half), FR-027, FR-058. **Text:** plan 3.8.

**Test first.** One case per code: `condition_element_unknown`, `condition_parameter_unknown`, `condition_parameter_unsuitable` (continuous; read-only), `condition_value_unknown`, `condition_duplicate`, `condition_value_ambiguous`; a condition on a family instance is accepted. Two entries for one element with different parameters are accepted.
Sampling, with a scripted host: the order of the calls for each preset (load, read, set each condition parameter to another of its values, load, read); equal readings are recorded as value names; a preset that leaves one parameter alone has that one left out; no preset, no call; only the named parameters are read.

**Implement** `conditionProblems(schema, parameters, shownWhile)` in `presentation-check.ts` and `sampleConditions` with the signature of plan 3.8. The caller passes the expanded parameters. No other file calls them yet.

**Gate:** ORCH.

### T046 [P] — Which value has a parameter now

**Files:** `src/validator/condition-values.ts`; new `tests/unit/condition-values.test.ts`, `tests/helpers/condition-cases.ts`. **Proves:** SC-011's table (pure half), FR-029. **Text:** plan 3.10, spec FR-029 and SC-011.

**Test first.** `condition-cases.ts` is one table of segments, each with the expected value name **and** the expected known start of a ramp: untouched; after `entry.parameters`; after a set; during and after a ramp and a sweep; after an entry preset and a `load_preset`, each with and without a recorded value; after an instant set of another parameter that cannot be automated; with
`'unknown'`: untouched, and after a set. The test runs `resolveSegment` and `conditionValues` over the same table, so they cannot drift apart. A ramp that ends exactly at `t` is over at `t`. A recorded value never becomes a ramp start.

**Implement** the replay; no clock, no I/O.

**Gate:** ORCH.

### T047 [P] — Conditions in the view model and the walk

**Files:** `src/validator/{presentation-state,presentation-walk}.ts`; `tests/unit/{presentation-state,presentation-walk}.test.ts` (new cases only). **Proves:** SC-011, FR-029. **Text:** plan 3.10.

**Test first.** `conditionsOf` gives the element's own conditions and those of every element around it, each once. `visibleIn` with values: shown; hidden by its own condition; by one of a parent; unknown; two conditions where one fails. Order: a tab, then a panel, then a cover, then the condition. Without `values` nothing is judged. The walk: a highlight ends when a
condition stops holding or becomes unknown, so `too_many_highlights` counts right; the problem carries `parameterId`, `values` and `isUnknown`.

**Implement.** The files still import types only.

**Gate:** ORCH.

### T048 [P] — Catalog, completeness and the author's tables

**Files:** `src/authoring/{catalog,complete}.ts`, `src/validator/tables.ts`; `tests/unit/{authoring-catalog,catalog-complete,validator-tables}.test.ts` (new cases only). **Proves:** SC-032, SC-033 (catalog halves), FR-028, FR-054, FR-058. **Text:** plan 3.9.

**Test first.** An element carries its own conditions only; a family stands once, with the default of each instance, and no instance as a single entry; a preset carries its recorded values; all three absent when empty; the catalogs of Profundum, Seraphis and the fixture are byte-equal. `complete.ts` reports each of the three that is missing, too much or different.
`parametersOf` in `tables.ts` expands families; the family's own ID is in a set of its own.

**Implement.** `serializeCatalog` keeps its form for everything that exists today (K1).

**Gate:** ORCH.

### T049 [P] — The files of a start preset

**Files:** `src/engine/start-preset.ts`; new `tests/unit/start-preset-files.test.ts`. **Proves:** SC-029 (refusals), FR-037 "Files" and "Inputs". **Text:** plan 3.11.

**Test first**, on temporary project folders with real files: preset missing; `..`; an absolute path; a link that leads out (made as a directory junction); an extension that is no `.vstpreset`; one with a wrong header; a `dependsOn` file missing and outside. Each gives its code and the file. A good one gives the hashes. `changedStartFile` names the first file with one changed byte, one that
is gone, and gives `null` for unchanged ones; a file that is not listed is not noticed.

**Implement** with `fs.realpath` and the existing `readPresetHeader`. No plugin name.

**Gate:** ORCH.

### T050 [P] — The adapter: flush, settle, preset by path

**Files:** `src/host/{adapter,clock}.ts`; `tests/unit/{host-adapter,host-clock}.test.ts` (new cases only). **Proves:** SC-029, FR-037 "Every reset". **Text:** plan 3.11 (Adapter, Stopping a wait).

**Test first**, with the fake process and clock. `captureState()` sends `{}` byte-equal to today; with `flush` it sends the flag; without the capability `flush` and `registerBaseline(…, settle)` throw `unsupported` and send nothing. `loadPresetFile` sends the same method as `loadPreset`. `resetToKnownState` with `settle`: apply, wait, one capture with a flush,
in this order, and nothing else; without `settle`: today's calls. An aborted `signal` ends the wait at once with `settle_aborted` and clears the timer; one that is aborted before the call sends nothing. `waitFor`: `'elapsed'`, `'aborted'`, no timer left.

**Implement.** `registerBaseline` keeps today's meaning without `settle`.

**Gate:** ORCH.

### T051 [P] — Settling, and the abort signal

**Files:** `src/engine/{start-state,control}.ts`; `tests/unit/engine-control.test.ts` (new cases only); new `tests/unit/engine-start-state.test.ts`. **Proves:** SC-029 (order of calls), FR-037. **Text:** plan 3.11.

**Test first**, against the fake host: exactly load, wait, capture with flush, wait, capture with flush, `registerBaseline(second, { settleMs })`; two different captures give `start_state_unsettled` and register nothing; `settleMs` 0 makes the same calls; an abort in either wait gives `aborted`, no fake time passes afterwards and nothing is
registered. `RunControl.abortSignal` is aborted by `requestAbort`, never by `requestPause`, and stays aborted.

**Implement.**

**Gate:** ORCH.

### T052 [P] — Innexus: the start state settles, and the preset for the lanes

**Files:** `plugins/innexus/tests/unit/processor/start_state_test.cpp`. **Proves:** SC-030 (plugin half), DS9. **Text:** plan 7.1 row 030, 10 (M19 prepare), spec SC-030.

- `Innexus_StartStateSettles` (`[innexus][presentation][start-state]`): the real processor and a harmonic WAV that the test writes to a temporary folder. Load, wait for the finished analysis with a bound, one call with zero samples: the state has the analysis and the detected envelope. The same state in a new processor with the same two steps gives equal bytes. An attack set
  afterwards keeps its value through the first block. **The control:** without the call of zero samples the first block overwrites it.
- `Innexus_WriteStartPreset` (`[.][start-preset]`): reads two paths from `KRATE_DEMO_START_WAV` and `KRATE_DEMO_START_PRESET`, fails with one line without them, names the WAV to the real processor, saves its state **at once**, before the analysis is in it, and writes a `.vstpreset` with the shared preset writer.

The plugin's code exists, so the first case is shown red with the control's order (rule 7). No file of `plugins/innexus/src/` changes.

**Gate:** NATIVE (green).

### T053 [P] — Shared vitest checks for sidecars, examples and walkthroughs

**Files:** new `tests/helpers/{sidecar-checks,example-checks}.ts`, `tests/unit/{sidecar-checks,example-checks}.test.ts`. **Proves:** SC-013, SC-031 (the assertions). **Text:** plan 3.12 (manual sections), 3.15, spec SC-013, SC-031, FR-038 to FR-044.

**Test first**, on invented data with one planted defect per rule. The helpers take the plugin's data as an argument and name no plugin.
- `sidecar-checks.ts`: numbers of singles, families, instances, pages, presets; every preset has a description and a use case; every page, or every listed manual section, has a feature that names it (`pandocIdentifier` as in `metadata-seraphis-sidecar.test.ts`); the listed sections and the listed others together are exactly the `##` headings of the
  manual; `presetRoot` and the number of files below it; "starting point" in the description of each preset whose name has the word "Init"; no ID of a "never mapped" list; every opted-in ID is hidden and writable in the parameter list; every parameter ID and name agrees with `parameter-list.json`.
- `example-checks.ts`: the set of files equals the action kinds of a catalog plus `walkthrough.json`; each file validates with 0 errors, warnings and review items, with and without a start preset; a pack is written to a temporary folder; the compiled walkthrough has one or two segments, 15 to 45 s in total, audible notes, a parameter change on a visible control, a
  preset, a highlight, a page or popup, and no `open` of an element that a passed list calls a preset browser.

**Gate:** ORCH.

### T054 [P] — `off-tree.mjs`, lane O19

**Files:** new `EV/off-tree.mjs`, `EV/off-tree.test.mjs`. **Proves (rules):** SC-017 (OFF half), SC-018, SC-022 (a). **Text:** plan 3.16, 7.1 rows 017, 018, 022, 8.2; model `P17/off-tree.mjs`.

**Test first**, with seams for processes: exit 2 with nothing started when an install switch is ON, the option has the wrong value in either tree, or a tracked file under `plugins/`, `dsp/` or `apps/` is changed; every build log goes through the warning check and one planted warning is red; a red gate, a missing fingerprint case and a comparison that differs are each
red by name; Vorago is included always (its OFF build must not change either). `EV/held.md` leaves out nothing here.

**Implement.** `build/krate-demo-off19` is configured with the ON command and `-DKRATE_PRESENTATION_API=OFF`. Per tree and program: object folder emptied, capped build, warnings. OFF tree: the named cases of SC-017 for each plugin, then the whole suites with the per-push filter; both trees: the fingerprints by name and
`node tools/compare-block-rate-fingerprints.js`. Everything through the profile wrapper with `--share 4`. Record `EV/records/lane-o19/result.json` with the commit.

**Gate:** EVID. Deferred to the main loop at close: run `node specs/krate-demo-phase19/evidence/off-tree.mjs`.

### T055 [P] — `lane-b19.mjs`

**Files:** new `EV/lane-b19.mjs`, `EV/lane-b19.test.mjs`. **Proves (rules):** SC-020, SC-022 (b), FR-049. **Text:** plan 10 (B19); model `P17/lane-b17-build.mjs`.

**Test first**, one planted defect per rule: an install switch ON, uncommitted build inputs: exit 2, nothing started; the bundle check gives 0 for the ON or 1 for the OFF bundle; a pluginval exit code that is not 0 (also a crash code); one line more in a listing of a system folder; a warning. The bundle path given to pluginval is absolute and inside a build tree.

**Implement** for one data file per call: capped builds of the plugin's bundle ON and OFF and of `krate_demo_host`, warnings, `tools/check-presentation-absent.js`, pluginval at strictness 5 with the bundle's path in a redirected profile, the listings before and after. The OFF bundle is removed by its full name. Record `EV/records/lane-b19-<p>/`.

**Gate:** EVID. Deferred: `node specs/krate-demo-phase19/evidence/lane-b19.mjs <data>`.

### T056 [P] — `lane-a19.mjs`

**Files:** new `EV/lane-a19.mjs`, `EV/lane-a19.test.mjs`. **Proves (rules):** SC-009. Model `P17/lane-a17-asan.mjs`.

**Test first:** an install switch ON is exit 2; a report of the sanitizer in any log is red, also when the program exits 0; each of `REQUIRED_CASES` must have run: the presentation and lifecycle cases of the five plugins (Vorago only with the yes) and of `shared_tests`, and every storm case by name.

**Implement** in `build-asan`, RelWithDebInfo, option ON, capped, sharded through `run-gate.js` and the profile. Record `EV/records/lane-a19/`.

**Gate:** EVID. Deferred: `node specs/krate-demo-phase19/evidence/lane-a19.mjs`.

### T057 [P] — `lane-m19.mjs`: metadata, onsets, start preset, settling time

**Files:** new `EV/lane-m19.mjs`, `EV/lane-m19.test.mjs`. **Proves (rules):** SC-015, FR-036, FR-037, FR-042. **Text:** plan 3.15 (README), 3.16, 10 (four M19 items); model `P18/lane-m18.mjs`.

**Test first**, with a scripted session: the parameters of `prepareParameters` are set in every session before its note; a start preset is loaded first, with the wait and the flush, also before each factory preset; the settling time is the first of 0.25, 0.5, 1, 2, 4, 8, 16, 30 s that equals the capture at 60 s, each on a fresh load; none equal is red;
a `settleMs` below three times the time, rounded up to a full second, is red and prints the right number; the pass bar is 90 % rounded up plus the default sound, at the unchanged floor and window; each slow preset is named with a sentence for its description. `--manual` renders the page and copies it byte by byte. `--snapshot` measures no onset. The README has SHA-256, commit and
command. A failed cleanup names the process.

**Implement** on Phase 18's exports where they are exported. Sessions, folders and temporary paths as M18. For a run configuration with `startPreset` the script writes the WAV (2 s, harmonic) and calls the hidden case that the data file names. No plugin name in the script: the case's name and program come from `acceptance-<p>.json`. Records:
`EV/projects/<p>/records/lane-m19/`, `onsets.json`; the snapshot with README goes to the snapshot folder. The record holds the wall clock and no private path.

**Gate:** EVID. Deferred: `node specs/krate-demo-phase19/evidence/lane-m19.mjs <data> --manual`, then without, later `--snapshot`.

### T058 [P] — `lane-r19.mjs`: smoke recordings and judgement

**Files:** new `EV/lane-r19.mjs`, `EV/lane-r19.test.mjs`. **Proves (rules):** SC-016, FR-045. **Text:** plan 10 (R19), 4.3 (`judgeFrames`); model `P18/lane-h18.mjs`.

**Test first:** exit 2 without the snapshot, the walkthrough, a B19 record for the bundle in use, or a start preset that the run configuration names; the order `init`, `metadata`, `validate`, `run`; a warning or a review item of `validate` is red; every segment needs an accepted recording, with audio where a note is played; no voice option is passed; frames are taken
at the times of highlights, pages and the questions of `judgeFrames`; `judgement.md` starts with every answer open; `--judge` is 0 only when every line says yes, 1 with an open line or a no.

**Implement** with the project in `F:/tmp/krate-demo-phase19/<p>/`. Records: hashes, logs, frames as small images, `judgement.md`; no video. The script prints first what the user has to do.

**Gate:** EVID. Deferred: `node specs/krate-demo-phase19/evidence/lane-r19.mjs <data>`, then `--judge`.

### T059 [P] — `lane-s19.mjs`: screenshots

**Files:** new `EV/lane-s19.mjs`, `EV/lane-s19.test.mjs`. **Proves (rules):** SC-021. **Text:** plan 7.1 row 021, 10 (S19), spec SC-021.

**Test first**, on small PNG files that the test makes: OFF, ON, OFF in this order; two OFF renders that differ: exit 2 with `NO RESULT, repeat the run`; ON differs by one pixel or by one image more: exit 1 with the image's name; an unclean work tree or a changed `plugins/<p>/images/`: exit 2.

**Implement.** Build `<p>_tests` in both trees, record both hashes, run `node tools/gen-screenshots.js <p> --no-build --build-dir <tree> --out <scratch>`. Compare decoded pixels with a decoder that is in the repository; if there is none, write a small one with `node:zlib`. Record `EV/records/lane-s19/`.

**Gate:** EVID. Deferred: `node specs/krate-demo-phase19/evidence/lane-s19.mjs`.

### T060 [P] — `unchanged-outputs.mjs` and the OFF source check

**Files:** new `EV/unchanged-outputs.mjs`, `EV/unchanged-outputs.probe.ts`, `EV/unchanged-outputs.test.mjs`, `EV/source-off.test.mjs`. **Proves:** SC-012 (second half), SC-019, FR-032, FR-048. **Text:** plan 3.16, 7.1 rows 012, 019; models `P18/unchanged-outputs.*` and Phase 17's source check.

**Test first.** `unchanged-outputs`: one changed byte in each of the five outputs is found; only texts of the listed rules are replaced, and an unlisted one is red. `source-off`: resolving the option as OFF finds a planted line outside the option in a `.cpp`, a header and a CMake list; the empty-diff list of SC-019 finds a planted change in each folder it names.

**Implement.** The base is a temporary `git worktree` or `git show` export of the phase base in the scratch folder, removed by its full name. Reference files: Profundum, Seraphis and the fixture. `source-off.test.mjs` compares the five plugins' `src/` and CMake lists and `plugins/shared` except its presentation folder and tests.

**Gate:** EVID; `unchanged-outputs.mjs` runs once now against today's tree and is green.

### T061 [P] — `check-phase19.mjs`

**Files:** new `EV/check-phase19.mjs`, `EV/check-phase19.test.mjs`. **Proves (rules):** SC-010 (review half), SC-025, SC-034, SC-035. **Text:** spec SC-010, SC-025, SC-034, SC-035, FR-040; model `P18/check-phase18.mjs`.

**Test first:** one planted defect for **each sentence** of the four criteria, on a planted folder. Checks, one function each with its name in the output: `exceptions`, `sidecarReviews` (one row per parameter or family, page, preset, feature and hint; the cited file and line exist), `hints` (each item of FR-040 by the catalog's IDs), `compliance` (the four statements of FR-053),
`documents` (FR-052), `identifierReviews` (review equals listing in both directions), `voragoRuling` (yes with quotation and date, or empty diff below `plugins/vorago/`, the baseline entry and E12 deferred), `baseCheck`, `slices` (this file: own closing task per slice; no task of another slice names a Vorago task as its input), `noPrivatePaths`.

**Implement.** It reads plugin IDs from the committed data, not from its own text. `--only <name,...>` runs some checks; a closing task uses it.

**Gate:** EVID.

### T062 [P] — `phase19-data.test.mjs`

**Files:** new `EV/phase19-data.test.mjs`. **Proves:** FR-036, FR-042. **Text:** plan 3.16 last row, 7.2.

For each plugin whose folder `EV/projects/<p>/` has an `acceptance-<p>.json`; the others are skipped **by name**: the data file, `lane-data.json` and `run-configuration.json` have their form and validate; 48000 Hz, 256 samples, stereo, the editor's size of the spec's table; the seed names this plugin; the working file's bytes equal the committed blob once it is
committed; when a snapshot is there: the README's SHA-256 equals the file's; with `startPreset`: `settleMs` against the measured time as soon as the record exists. A planted defect per rule in a temporary folder.

**Gate:** EVID (five skipped now).

### T063, T064, T065, T066 [P] — The identifier reviews of the four plugins (four tasks)

**Files:** T063 new `EV/identifier-review-gradus.md`; T064 `EV/identifier-review-innexus.md`; T065 `EV/identifier-review-membrum.md`; T066 `EV/identifier-review-ruinae.md`. **Proves:** FR-004, SC-010; it fixes FR-006, FR-010 to FR-014 as data. **Text:** plan 3.12, 3.14 (the plugin's part), guide §5, `contracts/presentation/common.schema.json`.

Four tasks, one agent each. The review is the **only** source of names for the plugin's table, texts, tests and sidecar. Read: `editor.uidesc`, the controller's view creation and view sync, `parameter-list.json`, `MANUAL.md`, and Seraphis's listing as a model. Tables of the file, in this order:
1. **Parameters:** `| VST ID | Host title | Semantic ID | Family and key | Mapped (or why not) |` for every mapped parameter or family; the not mapped hidden ones with their reason. The totals equal plan 3.12.
2. **Elements:** `| Identifier | Type | Parent | Label | Parameters | Key (tag, name, class, enclosing place) | Rectangle source | Template | Shows by parameter | Frame popup or dropdown | Paired with |`, one row per element. A control with one parameter has the identifier area + semantic ID.
3. **Templates:** each name in `template-names`, `ByTab` or `ByParameter`, or the reason why it has no row.
4. **Conditions:** `| Elements | Parameter | Values |`, the source of `shownWhile`; and the short list of what cannot be said.
5. **Views without an element,** each with its reason.
6. **Checked:** each identifier against the pattern (no three digits in a row, no `x`, `y`, `w` or `h` with digits), no double, every parent exists, tabs of a group share a parent.

- **Gradus:** nine lanes as tabs, the lane controls below their lane, the strum pairs, roll with four octaves, Markov editor, 3740 as a single read-only entry, 3811 not mapped, the speed curve controls (E21) in the short list.
- **Innexus:** two modulator panels told apart by their container, two popups, the conditions of plan 3.14, the drop overlay in the short list.
- **Membrum:** `pad_grid` with Selected Pad, 32 pads, both mode templates with their own prefixes, three popups. Pad controls name their family in the description and no parameter.
- **Ruinae:** four groups with a parent each, ten dropdown entries, all templates and groups of plan 3.14, six popups. The element rows are grouped by main tab, so that T103 and T104 can work side by side.

A view that cannot be told apart by tag, name, class, enclosing place or child index: **STOP AND SURFACE** (plan 9; a `uidesc` change goes to the user).

**Gate:** none; each task checks its tables with a scratch script and quotes the counts.

---

## G6 — Helper, probe and host code [P]

The cases of G5 are the failing tests. Headers are frozen; private members may be added to the header of the own module.

### T070 [P] — Table: rules and derived facts

**Files:** `H/presentation_element_table.cpp`. **Proves:** SC-005 (table cases), FR-020, FR-022. **Text:** plan 3.1.

`canBeHidden` and `scrollContainerAround` computed once; `actionsOfRow`; `ScrollContainer` served; the six refusals. Tables of Profundum, Seraphis and the made-up plugin of the older cases give the same model, order and listing. ODR search for each new name. **Gate:** NATIVE.

### T071 [P] — The watcher and binding again

**Files:** `H/presentation_view_watch.{h,cpp}`, `H/presentation_bindings.{h,cpp}`. **Proves:** SC-005 (rebuild, clipping), FR-016, FR-017. **Text:** plan 3.3 in full; it names the VSTGUI functions and why each order is right.

- A callback clears pointers and sets a flag, and nothing more: VSTGUI is in the middle of its work. The watcher tells the provider through `ViewGone`.
- Containers that are added are watched at once, in `viewContainerViewAdded`, inner ones included; a set keeps one from being registered twice; listeners are taken off in `viewWillDelete`, because VSTGUI asserts that none is left.
- `shownPart`: invisible ancestors, the visible part of the scroll container, `PartOfView` moved by the view's own place. `containerIsSettled` by the number of children and the alpha value only. Paired rows bind to the same view.

**Gate:** NATIVE.

### T072 [P] — The provider: requests that wait, scrolling, frame popups

**Files:** `H/presentation_provider.{h,cpp}`, `H/presentation_{editor,menus,operations,overlays,view_state}.{h,cpp}` as far as needed. **Proves:** SC-005, FR-015, FR-018, FR-020, FR-021. **Text:** plan 3.4 in full.

- `PendingWork` with the four kinds and the ends of the plan's table; `kShownGrace` = 100 ms, on the injected clock; only rows with `canBeHidden` wait.
- `rebindRows` before a request is answered and at the start of a tick. Order of the refusals as the plan says.
- `scroll_to` through frame coordinates for deeper views, `makeRectVisible`, read back, then `completed`; `scrollFraction` with the two signs of the plan; `resetViews` resets offsets, popups and pages.
- One popup at a time, menus counted; the popup of a hidden or destroyed view closes first.
- `scrollFraction` and the action list go into the existing wire members; the contract, the codec and the lock file do not change. Profundum and Seraphis answer in the same tick as before.

**Gate:** NATIVE.

### T073 [P] — Probe: the walker and the schema group

**Files:** `TH/presentation_frame_walker.h`, `TH/presentation_conformance_schema.h`. **Proves:** SC-001, FR-003, FR-024. **Text:** plan 3.6.

The walk visits conditions as the plan's six points say: condition first, then the tabs; one place per template and tab. The two new ways to show and what an element has as parameters then. A popup may be shown by a plain container. Without the hook the places are those of today. **Gate:** NATIVE.

### T074 [P] — Probe: sweep, comparison and new checks

**Files:** `TH/presentation_conformance_{run,sweep,operations,highlight,threading,interface}.h` as far as needed. **Proves:** SC-001, FR-024. **Text:** plan 3.6.

The sweep calls `satisfyCondition` before an element's checks and the returned function after them, also when a check fails. The four new checks have bodies. `audio.parameters` leaves out `pageSwitches`, and a listed ID that is not hidden or can be automated is a finding. `scroll.in_view` becomes due with a scroll container. No old check changes. **Gate:** NATIVE.

### T075 [P] — The shared test session

**Files:** new `TH/presentation_test_session.h`. **Proves:** FR-009, DS11. **Text:** plan 3.7.

As the plan's class. The preset folders are set through `usePresetFolders` **before** the editor opens; `openEditor` returns false when the platform refuses the window, and never falls back. `setParameterAsHost`: controller, then one processed block. The destructor closes, terminates and calls `checkFoldersUntouched()`: the seed is byte-equal, the preset folders hold
the test's files only, `filesWritten()` is empty. The component handler counts edits. No plugin header, no Win32 header, no fixed sleep. T085 compiles it for the first time. **Gate:** NATIVE.

### T076 [P] — Host: the output list

**Files:** `host/src/output_params.cpp`. **Proves:** SC-014, FR-033. **Text:** plan 3.13, PD9, PD10.

One slot per dumped parameter, `static_assert` on lock-free atomics, sorted IDs with a binary search, `nullptr` for an unknown ID, the last point of a block wins. No allocation outside `configure`, no lock. **Gate:** NATIVE, ORCH (source rules).

### T077 [P] — Host: the way to the UI thread, and the flush

**Files:** `host/src/{process_loop,host_methods}.{h,cpp}`, and the host file that builds `host.ready` if it is another one. **Proves:** SC-014, SC-030, FR-033, FR-037. **Text:** plan 3.13.

- `RunResources` gives the list; `publishFromAudio()` after `process()`; `dropFromAudio` before the mirror push; `drainOnUi` first the mirror, then the output values; the writer asks `hasWork()`; the last drain takes the rest.
- `flushStoppedLive(true)` passes every early return but the run-state test, also the one that Phase 25 added (row 1 of `base-check.md`). It passes a local `LastValueChanges` and hands its values to the controller.
- `flush` is read and checked; the capability `stateCaptureFlush: true` is announced. No log line and no message per value.

**Gate:** NATIVE, ORCH.

---

## G7 — Wiring in the application, and the proof of the session (sequential)

### T080 — The generator

**Files:** `src/metadata/{generate,snapshot,views,index}.ts` as far as needed; `tests/unit/{metadata-conditions,metadata-condition-sampling,metadata-families,metadata-generate}.test.ts`; `tests/helpers/metadata-fixtures.ts`; `EV/test-edits.md`. **Proves:** SC-011, SC-032, SC-033, FR-027, FR-054 to FR-058. **Text:** plan 3.8.

**Test first.** The snapshot carries families in the authoring view and every instance as an ordinary entry in the adapter view; an opted-in hidden parameter is in both; hidden ones that nobody maps are listed in the report. `shownWhile` is copied and checked: one refused snapshot per code of T045, and no file is written. **Without a presentation schema** the member is left out, the
report has the line of plan 3.8, and 0 presets are loaded. With it, `presets[].conditionValues` is there; without `shownWhile` no preset is loaded for it. The sampling session gets the map of the presets found. The views of Profundum, Seraphis and the fixture are byte-equal.

**Implement.** The caller expands families once and passes the result on.

**Gate:** ORCH.

### T081 — The validator accepts and refuses, with its texts (one step)

**Files:** `src/validator/{catalog,semantic,semantic-host,semantic-input,semantic-parameters,semantic-references,rules}.ts` as far as needed; `authoring/{FORMAT,AUTHORING}.md`; `tests/unit/{validator-conditions,validator-families}.test.ts` (new), `tests/unit/{validator-presentation,validator-catalog,format-doc,authoring-doc,report-text,rules-table}.test.ts`, `tests/helpers/pin-report-texts.ts` output, `tests/fixtures/demo-files/rules/**`
(new cases); `EV/test-edits.md`. **Proves:** SC-011, SC-013, SC-032, SC-033, FR-029, FR-031, FR-055. **Text:** plan 3.9 (`indexCatalog`), 3.10, 4.2 row 1.

**Test first.** `validator-conditions.test.ts`: the table of `condition-cases.ts` through `validateDemo`: `element_unavailable` with the parameter and its values; "set it first" when the value is unknown; accepted after a recorded preset value, refused when it hides or is missing. `validator-families.test.ts`: an instance is set, ramped and used in a condition like a single parameter; an unknown instance and a
family ID are `unknown_parameter` with instances as nearest names; a non-automatable instance forgets all values. `format-doc.test.ts`: the new passages exist, and every fenced example still validates.

**Implement in this one task,** so that no gate sees a rule that the author's text does not state: `indexCatalog` expands families; `semantic-host.ts` passes the conditions and values; the hint in `rules.ts`; `FORMAT.md` `### presentation` (conditional elements), a new short section on parameter families, "Known start values" (recorded preset values, what forgets a value); `AUTHORING.md` "Reading the elements" and
how to read a family. Invented plugin only. Then `npm run pin:reports`.

**Verify:** every example of `FORMAT.md`, the sets of Profundum and Seraphis, `tests/fixtures/demo-files/**` and the committed trial files validate as before. `unchanged-outputs.mjs` is green with the listed rule text. The main loop commits `rules.ts`, `FORMAT.md` and `AUTHORING.md` together. **Gate:** ORCH.

### T082 — The engine expects a highlight to end

**Files:** `src/engine/{compile,presentation-tracker}.ts`, and `segment.ts` where it passes the member on; new `tests/unit/engine-presentation-conditions.test.ts`. **Proves:** SC-011, FR-030. **Text:** plan 3.10 (Engine).

**Test first:** a set that hides a highlighted element: its end is accepted with an event, without one, and in the drain after; any other change is still unexpected; a preset load that can hide it; a change that cannot hide it stores nothing. A plan without conditions is byte-equal.

**Implement** `mayEndHighlights` per action that changes a parameter or loads a preset.

**Gate:** ORCH.

### T083 — The engine loads, settles, checks and stops the start preset

**Files:** `src/engine/{run,segment,cleanup,execution-log,start-values,run-configuration}.ts` and the resume comparison; new `tests/unit/engine-start-preset.test.ts`; `tests/unit/{engine-segment,engine-cleanup,engine-run-failures,run-configuration}.test.ts` (new cases); `EV/test-edits.md`. **Proves:** SC-029, FR-032, FR-037. **Text:** plan 3.11 in full.

**Test first**, scripted host and fake clock, every point of SC-029 and of plan 7.1 row 029:
- the list of calls before the first segment; the wait and the flush before entry preset and parameters after **each** reset: attempt, run-time reads, cleanup, second validation, second session;
- each refusal of T049 with 0 host starts; `foreign_class`; `start_state_unsettled`; a host without the capability: `host_flush_unsupported`, no preset loaded;
- a preset or `dependsOn` file that changes between two attempts and before a second session: `start_preset_changed`;
- an abort during the first settle wait, an attempt's reset and the cleanup's own wait: no further recording, no fake time afterwards, `stateReset` skipped with the plan's detail, the host shut down and not killed; a pause during a wait: the wait ends normally and the run goes on after `continue`;
- `--resume`: one changed byte in the preset, and one in a `dependsOn` file, records the segment again; unchanged files keep it;
- **without the member the list of host calls, the log and the cleanup equal those of the base.**

**Implement** as the plan says: check in `preconditions`; the capability and the hashes in `openSession`; reasons leave as `SessionRefused` and `run.ts` passes them on; `ctx.control.abortSignal` to every reset. Until T084 the known values stay `'defaults'`, and no committed configuration names a start preset.

**Gate:** ORCH.

### T084 — No value is known with a start preset, with its texts (one step)

**Files:** `src/validator/gate.ts`, `src/cli/validate.ts`, `src/engine/run.ts` (the context); `authoring/FORMAT.md`; `tests/unit/{validator-conditions,format-doc,validate-run-configuration,engine-start-preset,engine-narration-plan}.test.ts`; `EV/test-edits.md`. **Proves:** SC-011 (start-preset rows), SC-013, FR-029, FR-031. **Text:** plan 3.10 (`gate.ts`), 4.2 row 2.

**Test first.** With a start preset in the run configuration: an untouched condition is `element_unavailable`, a ramp on an untouched parameter is accepted with a start read at run time, after a set both are known; the report has `startPreset: true`, and not without the member. Compiler, narration plan and engine give the same answer as the validator for
these rows. `format-doc.test.ts` finds the words "start preset" in "Entry state" and in "Known start values".

**Implement.** `ValidatedDemo.segmentStart` is set by the gate only, from `ValidationContext.startPreset`, which `validate` and `run` read from the project's run configuration. `FORMAT.md`: a project can have a start preset, each segment starts from it, no value is known until the file sets it; a preset with a sample holds that sample's absolute path, so the project works in that folder only. Pin the
reports again if their text changed. `export-pack` keeps its default run configuration.

**Verify:** all committed examples validate; `unchanged-outputs.mjs` is green. **Gate:** ORCH.

### T085 — The shared session works on a product plugin

**Files:** `plugins/gradus/tests/unit/presentation/{presentation_support.h,presentation_support.cpp,presentation_views_test.cpp}`; `TH/presentation_test_session.h` (corrections). **Proves:** FR-009.

`presentation_support` gives Gradus's traits: preset folders through `replacePresetManagerForTest`, two small test presets, the editor's description file. **Test first:** `Gradus_PresentationSession` (`[gradus][presentation][ui][lifecycle]`): the editor opens on the never shown window with a platform frame, the service answers a negotiation, `setParameterAsHost` reaches controller and processor, the editor closes, and the
end checks pass; a file that the case plants in a preset folder is found; an edit is counted. Four plugins copy this in G8, so what is wrong in the session is fixed here.

**Verify:** capped build of `gradus_tests`; `node tools/run-gate.js` with `[presentation]` over the reached programs. **Gate:** NATIVE.

---

# Slices Gradus, Innexus, Membrum, Ruinae

## G8 — The four plugins written, and the guide [P]

**Part of each plugin task of this group.** The identifier review of G5 binds every name, parent, key, template and condition. A name that turns out wrong is corrected in the review by the binding task of G9; here the task reports it. Text: plan 3.14 (common table and the plugin's part), 9; model: Seraphis's files of the same name. No [P] task builds
C++, so each names in its notes what it could not check. Nothing in the processor, parameters, state, presets or resources changes. The tests are written against the review and the spec, not against the table.

**Tables:** constexpr row builders in the plugin's own namespace, `schemaRevision` 1, labels of 1 to 64 characters, descriptions of at most 512, the highlight styles that the helper offers. **Adapters:** only what an editor click changes, never `performEdit`, no coordinates out.

**Tests, common set** (`<p>` and `<P>` filled in; `presentation_support.{h,cpp}` has the traits and the hooks, `satisfyCondition` from the sidecar's `shownWhile` included):
- `<P>_PresentationSchemaMatchesEditor`: every clause of SC-003 and plan 7.1 row 003, counts by type as literals from the review;
- `<P>_PresentationTexts`: `checkElementTable` empty; identifier = area + semantic ID;
- hidden `<P>_PresentationSchemaListingWrite` (`[.][presentation-listing]`), as Seraphis's;
- `<P>_PresentationConditions`: the parts of SC-007, in both directions, from `plugins/<p>/demo/metadata.json`; the short list's rows are entries of `exceptions.md`;
- no case calls the probe (correction 6).

**Sidecars** (`plugins/<p>/demo/metadata.json`): numbers of plan 3.12, IDs of the review, `presetRoot`, all presets with a description and a use case, features per page or listed manual section, `shownWhile` from the review, the hints of FR-040. Every statement comes from a source that FR-039 names. Instance lists may come from a scratch script; texts are written once per family. With it:
`tests/unit/metadata-<p>-sidecar.test.ts` (test first, on `sidecar-checks.ts`, literals), `tests/host-real/metadata-<p>.test.ts` (opt-in, variable `KRATE_DEMO_<P>_VST3`, refuses a path outside a build tree; model `metadata-seraphis.test.ts`), and the data files `EV/projects/<p>/{acceptance-<p>,run-configuration,lane-data}.json` (plan 3.15, 4.3). A run configuration starts without
`audibleWindowMs` 0 unless the plan says so.

**Gate of the group:** ORCH green; NATIVE as in "Expected reds".

### T090 [P] — Gradus: table and texts

**Files:** `plugins/gradus/src/controller/{presentation_schema.h,presentation_schema.cpp,presentation_parameter_texts.h}`. **Proves:** FR-001, FR-006, FR-011.

Nine lanes with `PartOfView`; the lane controls below their tab; the strum pairs with `pairedWith`; `roll` as `scroll_container` in `PianoRollContent` (`ByParameter`) with four octaves; the capability `ScrollToElement`; the Markov editor and the speed curve controls with `showsByParameter`; ring display and lane editors as regions with length and speed.

### T091 [P] — Gradus: adapter

**Files:** `plugins/gradus/src/ui/presentation_adapter.{h,cpp}`. **Proves:** FR-011, FR-019.

`selectedSegment` and `selectSegment` through `DetailStrip::selectLane`; `partOfView` for segment i of the lane bar and for the octaves, with the functions of `piano_roll_view_logic.h`; the preset browser as the frame popup or `isPresetBrowser`, whichever the review chose.

### T092 [P] — Gradus: tests

**Files:** `plugins/gradus/tests/unit/presentation/{presentation_schema,presentation_views,presentation_scroll,presentation_conditions}_test.cpp`, `presentation_support.{h,cpp}` there. **Proves:** SC-003, SC-004, SC-007, SC-009, SC-010.

The common set, and: `Gradus_PresentationScrollTo` with every sentence of SC-004, read from the live `CScrollView`; `Gradus_PresentationLaneTabs`: the middle of each segment through the bar's own hit test; `Gradus_PresentationStrumPairs`: exactly one of two elements is visible; `Gradus_PresentationRebuildStorm`
(200 rounds of Source Mode with requests arriving and the editor closing). `Gradus_PresentationSession` of T085 stays.

### T093 [P] — Gradus: sidecar and project data

**Files:** new `plugins/gradus/demo/metadata.json`; new `tests/unit/metadata-gradus-sidecar.test.ts`, `tests/host-real/metadata-gradus.test.ts`; new `EV/projects/gradus/{acceptance-gradus,run-configuration,lane-data}.json`. **Proves:** SC-031, FR-036, FR-038 to FR-041, FR-057.

94 singles, 19 families, 625 instances (576 step parameters), 9 pages, 60 presets; the opt-in on the ten hidden step families; not mapped: the eight playheads and 3811, by ID in the test. Hints: audition voice in every segment, tempo, Source Mode Sequencer, a roll step is a rest until it is set, E21. `lane-data.json` prepares the audition voice and judges the scrolled octave and two step markers.

### T094 [P] — Innexus: table and texts

**Files:** `plugins/innexus/src/controller/{presentation_schema.h,presentation_schema.cpp,presentation_parameter_texts.h}`. **Proves:** FR-001, FR-012.

No tab, no template. Two frame popups; the six conditional groups with `showsByParameter`; the modulator panels by `EnclosingPlace::childOfContainer`.

### T095 [P] — Innexus: adapter

**Files:** `plugins/innexus/src/controller/presentation_adapter.{h,cpp}`. **Proves:** FR-012, FR-021.

The four popup functions for `preset_browser` and `envelope_overlay`, through the controller's own open and close. No `selectSegment`.

### T096 [P] — Innexus: tests

**Files:** `plugins/innexus/tests/unit/presentation/{presentation_schema,presentation_views,presentation_popups,presentation_conditions}_test.cpp`, `presentation_support.{h,cpp}` there. **Proves:** SC-003, SC-005 (late condition), SC-007, SC-008, SC-010.

The common set, and: `Innexus_PresentationPopups` (every clause of SC-008); `Innexus_PresentationLateCondition`: set Exciter Type as a host and highlight a control of the new panel at once, without pumping in between: `completed`; `Innexus_PresentationModulatorPanels`: each row binds in its own panel.

### T097 [P] — Innexus: sidecar and project data

**Files:** new `plugins/innexus/demo/metadata.json`; new `tests/unit/metadata-innexus-sidecar.test.ts`, `tests/host-real/metadata-innexus.test.ts`; new `EV/projects/innexus/{acceptance-innexus,run-configuration,lane-data}.json`. **Proves:** SC-031, FR-036 to FR-041.

90 singles, no family, no page, 54 presets; a feature for each of the 15 manual sections of plan 3.12, the other five by name. Hints: a sound source is needed, how the project gives it one, no value is known at the start of a segment. The run configuration names `start/innexus-start.vstpreset`, `dependsOn: ["start/tone.wav"]` and a first `settleMs` that M19 corrects; `acceptance-innexus.json` names the hidden case of T052. No absolute path.

### T098 [P] — Membrum: table and texts

**Files:** `plugins/membrum/src/controller/{presentation_schema.h,presentation_schema.cpp,presentation_parameter_texts.h}`. **Proves:** FR-001, FR-006, FR-013.

`pad_grid` with Selected Pad; 32 pads as regions with `PartOfView`, without parameters; the templates `SelectedPadSimple` and `SelectedPadAdvanced`, both `ByParameter`, with elements of their own; UI Mode's toggle; three frame popups. The description of a pad control names its family and that it edits the selected pad.

### T099 [P] — Membrum: adapter

**Files:** `plugins/membrum/src/ui/presentation_adapter.{h,cpp}`. **Proves:** FR-013, FR-019, FR-021.

`partOfView` for a pad with the grid's own arithmetic (4 rows of 8); `kit_browser`, `pad_browser`, `envelope_overlay` by name. UI Mode and Selected Pad are never set here.

### T100 [P] — Membrum: tests

**Files:** `plugins/membrum/tests/unit/presentation/{presentation_schema,presentation_views,presentation_popups,presentation_conditions}_test.cpp`, `presentation_support.{h,cpp}` there. **Proves:** SC-003, SC-007 to SC-010.

The common set (the schema case asserts the parameter of UI Mode's toggle and of `pad_grid` by name, and none for the other pad controls), and: `Membrum_PresentationPads`: each rectangle's middle through `PadGridView::padIndexFromPoint`; `Membrum_PresentationPopups`, with the folders of both preset managers; `Membrum_PresentationRebuildStorm` (UI Mode, 200 rounds). Preset
folders through `kitPresetManagerForTest` and `padPresetManagerForTest`.

### T101 [P] — Membrum: sidecar and project data

**Files:** new `plugins/membrum/demo/metadata.json`; new `tests/unit/metadata-membrum-sidecar.test.ts`, `tests/host-real/metadata-membrum.test.ts`; new `EV/projects/membrum/{acceptance-membrum,run-configuration,lane-data}.json`. **Proves:** SC-031, FR-036, FR-038 to FR-041, FR-054, FR-056.

Nine singles (Selected Pad with the opt-in), 70 families of 32, no per-pad parameter as a single entry, no page, 20 kits from `../resources/presets/Kit Presets`; a feature for each of the 14 manual sections. Hints: which note plays which pad with a note for one pad of each kind, a kit can change UI Mode, Selected Pad forgets all known values, so UI Mode is set again. `lane-data.json` has a note that a pad of
every kit answers, with its source (K8).

### T102 [P] — Ruinae: parameter texts

**Files:** `plugins/ruinae/src/controller/presentation_parameter_texts.h`. **Proves:** FR-001, FR-004.

One text per single parameter and per family of the review: 403 singles and 16 families.

### T103 [P] — Ruinae: rows of Sound and Mod

**Files:** `plugins/ruinae/src/controller/{presentation_rows_sound.h,presentation_rows_mod.h}`. **Proves:** FR-014.

Constexpr arrays of rows, each header with the elements of one main tab. Sound: the templates of oscillator A and B, `filter` and `distortion` with their two tabs each and the type templates. Mod: `modulation_sources` with ten `DropdownEntry` tabs, the matrix, the conditional groups.

### T104 [P] — Ruinae: rows of FX and Seq

**Files:** `plugins/ruinae/src/controller/{presentation_rows_fx.h,presentation_rows_seq.h}`. **Proves:** FR-006, FR-014.

FX: delay types, modulation type with four values, reverb. Seq: arpeggiator lanes and trance gate as regions with their length and rate (E11), the Euclidean groups, free or note value.

### T105 [P] — Ruinae: the table put together, and the adapter

**Files:** `plugins/ruinae/src/controller/{presentation_schema.h,presentation_schema.cpp,presentation_adapter.h,presentation_adapter.cpp}`. **Proves:** FR-014, FR-018, FR-021.

- The table: four main tabs, common elements outside the tabs, six frame popups, all declared templates with their choice, the four row headers in the order Sound, Mod, FX, Seq.
- The adapter: `selectSegment` calls `Controller::setParamNormalized` on the switch of the group and nothing that sends an edit. Three envelope popups over one overlay; the drawer's state from the accessor of T033, `Opening` and `Closing` while it slides.

### T106 [P] — Ruinae: tests

**Files:** `plugins/ruinae/tests/unit/presentation/{presentation_schema,presentation_views,presentation_popups,presentation_conditions}_test.cpp`, `presentation_support.{h,cpp}` there. **Proves:** SC-003, SC-006 to SC-010.

The common set, and: `Ruinae_PresentationRebuiltViews` (every sentence of SC-006; the hooks list the four page switches); `Ruinae_PresentationPopups` (the drawer's rectangle at `completed`); `Ruinae_PresentationRebuildStorm`; `Ruinae_PresentationConditions` split into one case per main tab, and `Ruinae_PresentationConditions_Both` for the Phaser rate (SC-007, second part).
Part three compares which elements show, without a presentation request, and sets parameters on the controller only (K6).

### T107 [P] — Ruinae: sidecar without presets

**Files:** new `plugins/ruinae/demo/metadata.json`; new `tests/unit/metadata-ruinae-sidecar.test.ts`. **Proves:** SC-031, FR-038 to FR-041, FR-057.

403 singles, 16 families, 344 instances (288 step parameters), 18 pages, features, `shownWhile`, hints (which types show which controls, by the IDs of all five type menus; set a type after a preset). `presets` stays empty here and is the one expected red of its test. Not mapped, by ID in the test: the hidden read-only ones, the Bezier points, 2205, 3510 to 3512 and the four switches.

### T108 [P] — Ruinae: preset texts and project data

**Files:** new `EV/projects/ruinae/{sidecar-presets,acceptance-ruinae,run-configuration,lane-data}.json`; new `tests/host-real/metadata-ruinae.test.ts`. **Proves:** FR-036, FR-039, FR-041.

`sidecar-presets.json` holds the array `presets` of the sidecar for all 168 presets, from the preset generator's definitions, in the form that T113 puts into the sidecar. It is removed there.

### T109 [P] — The guide and the contract text

**Files:** `specs/krate-demo/contracts/{presentation-implementers-guide,presentation-api}.md`; new `EV/guide.test.mjs`. **Proves:** SC-026, FR-052. **Text:** spec FR-052, DS7; model `P17/guide.test.mjs`.

**Test first:** the copy of the guide's test for this phase also knows the new hooks, `RectSource` values, `TableRule` names, row members, adapter functions and test helper files; a name in the guide that no file has is red, and so is a new row member that the guide does not name.
**Write:** the row for scroll containers in §9 goes; sections for scroll containers, rebuilt views and fades, parts of views, several popups, conditional elements with `shownWhile` and the grace, dropdown entries and pairs, and the shared session come. `presentation-api.md`: the "Proved by" rows of `scroll_to` name `Gradus_PresentationScrollTo`; PD20 with its four conditions (hidden, not
automatable, unsaved, not used by the processor) and the dropdown entries. The contract stays 1.0. **Gate:** EVID, also `P17/guide.test.mjs` when its phase's copy still has to hold.

---

## G9 — Each plugin bound and green (sequential)

**Part of each task of this group.** The cases of G8 are the failing tests.
1. Capped build of `<p>_tests`, 0 warnings. Compile errors are fixed in the plugin's presentation files. A fault of the helper, probe or session is fixed **there**, for every plugin, with a case in `shared_tests` or a fixture negative first; the frozen signatures stay.
2. Write `presentation_conformance_test.cpp` with `<P>_PresentationConformance` over `conformanceHooks()` plus the plugin's own hooks, **and in the same step** take the plugin out of `tools/lint-plugin-presentation-baseline.json` (FR-008).
3. Compare table and review. A wrong name is corrected in the review, table, texts, sidecar and tests together.
4. Write `plugins/<p>/tests/data/presentation-schema.r1.txt` with the hidden listing case, read it line by line against the review, and only then let `<P>_PresentationSchemaMatchesEditor` compare with it.
5. SC-007 against the sidecar. A forgotten condition is corrected in review and sidecar. One that `shownWhile` cannot say becomes a row in `exceptions.md`, a line in the test's short list and a hint, in this order.
6. All `[<p>][presentation]` cases green through the profile wrapper and `run-gate.js`; then the named cases of SC-017 in the ON tree: `<P>_PresetStatePaths`, `<P>_ProcessAllocatesNothing`, zoom, roster and editor-lifecycle cases. A case over 15 s is split by tab.
7. In `apps/krate-demo`: `npx vitest run tests/unit/metadata-<p>-sidecar.test.ts`. EVID: `phase19-data.test.mjs`.
8. `./tools/run-clang-tidy.ps1 -Target <p> -BuildDir build/windows-ninja -Jobs 4`: 0 warnings. The database must have the option ON, or the new files are not in it; when it is not, the notes name the configure command.
9. `lint-plugin-presentation.js` with `--self-test`, `lint-presentation-api-guard.js`, `lint-plugin-editor-baseline.js`, `lint-plugin-state-paths.js`, `lint-audio-thread-allocations.js`, `lint-option-menu-popup.js`, `lint-odr.js`: exit 0, no baseline grows. `git diff --stat <phase base> -- plugins/<p>` lies in rule 1's fence.

**Files, each task:** the plugin's presentation files, tests, listing, sidecar and review; `EV/projects/<p>/*`; `tools/lint-plugin-presentation-baseline.json`; `EV/{exceptions,test-edits}.md`; and `H/`, `TH/`, `ST/` files for a fault of point 1. **Proves:** SC-001, SC-002, SC-003, SC-007, SC-010, SC-017 (ON half). **Gate:** NATIVE, ORCH, TOOLING.

### T110 — Gradus

First, because it proves scrolling and rebuilt views in the smallest editor. Also SC-004 and `scroll.in_view` in the probe's report. `Gradus_PresentationRebuildStorm` runs here without ASan.

### T111 — Innexus

Also SC-005's `Innexus_PresentationLateCondition` and SC-008. If the late condition needs more than the 100 ms of the grace, stop: the value must stay below `LIMITS.settleMs` (K4), and the plan has to be changed.

### T112 — Membrum

Also SC-008 with both preset managers. The two parameters by name in the schema case.

### T113 — Ruinae: bound, listed, conformant

**Also in Files:** `EV/projects/ruinae/sidecar-presets.json` (removed). Points 1 to 4, 7 and 9. First put the presets of T108 into the sidecar. `presentation_views_test.cpp`, `_popups_` and `_conditions_` may stay red until T114; they must compile.

### T114 — Ruinae: rebuilt views, popups, conditions

Points 5, 6, 8: SC-006, SC-007 with both parts, SC-008. Measure each case's time and write it into the notes. Part three is split further when it is over 15 s, never thinned out.

---

# Slice Vorago (only with the user's yes)

## G10 — Vorago: scaffold and names (sequential)

**Part of each Vorago task of G10 to G17:** read `EV/vorago-ruling.md` first. Without the user's own yes: return done, "skipped: no ruling", change nothing (rule 2).

### T120 — Vorago: scaffold and parameter numbers

**Files:** `plugins/vorago/CMakeLists.txt`, `plugins/vorago/tests/CMakeLists.txt`, `plugins/vorago/src/controller/controller.{h,cpp}`; new placeholders `plugins/vorago/src/controller/{presentation_schema.h,presentation_schema.cpp,presentation_parameter_texts.h}`, `plugins/vorago/src/ui/presentation_adapter.{h,cpp}`; new
`plugins/vorago/tests/unit/presentation/{parameter_numbers,presentation_schema,presentation_views,presentation_conformance}_test.cpp`, `presentation_support.{h,cpp}` there; new `EV/projects/vorago/parameter-list.json`.

The nine points of G4's common part. The transport interface joins the controller **in the ON build only**; the interface set of the OFF build, frozen since 1.0.0, stays as it is. Numbers: 110 registered, 2 hidden (Sustain Pedal, Channel Pressure), 108 mapped. A number that differs: `blocked`.

**Gate:** NATIVE.

### T121 — Vorago: identifier review

**Files:** new `EV/identifier-review-vorago.md`. As T063 to T066: seven page tabs in one group at the top level, 108 controls and menus, the ecosystem view as a region, the preset browser. No condition, no template. **Gate:** none.

---

## G11 — Vorago written; sidecar reviews; plugin documents [P]

### T130 [P] — Vorago: table and texts

**Files:** `plugins/vorago/src/controller/{presentation_schema.h,presentation_schema.cpp,presentation_parameter_texts.h}`. The common part of G8 for tables; plan 3.14 "Vorago".

### T131 [P] — Vorago: adapter

**Files:** `plugins/vorago/src/ui/presentation_adapter.{h,cpp}`. `selectSegment` sets the strip's value and calls the sub-controller's `valueChanged`, the path of a click; the strip's session tag sends no edit.

### T132 [P] — Vorago: tests

**Files:** `plugins/vorago/tests/unit/presentation/{presentation_schema,presentation_views}_test.cpp`, `presentation_support.{h,cpp}` there. The common set of G8 without conditions, and `Vorago_PresentationPages`: all seven pages, 0 edits, equal state bytes; the preset browser opens and closes on the temporary folders.

### T133 [P] — Vorago: sidecar and project data

**Files:** new `plugins/vorago/demo/metadata.json`; new `tests/unit/metadata-vorago-sidecar.test.ts`, `tests/host-real/metadata-vorago.test.ts`; new `EV/projects/vorago/{acceptance-vorago,run-configuration,lane-data}.json`. 108 singles, 7 pages, 43 presets, `audibleWindowMs` 0, "starting point" in the description of `- Init -`. Hint: notes start slowly and ring long, with the IDs of the
parameters that shorten them.

### T134, T135, T136, T137 [P] — Review of the sidecars of Gradus, Innexus, Membrum, Ruinae (four tasks)

**Files:** T134 new `EV/records/sidecar-review-gradus.md`, `plugins/gradus/demo/metadata.json`; T135 the same two for `innexus`; T136 for `membrum`; T137 for `ruinae`. **Proves:** FR-039, SC-025 (rows). Four tasks, one agent each, **not the one that wrote the sidecar** (correction 12).

One row per parameter or family, page, preset, feature and hint: `| ID | Statement | Source (file:line) | Finding |`. The reviewer opens every cited line. A statement without a source is corrected in the sidecar or removed. IDs, numbers and conditions do not change here; a wrong one is reported. Afterwards `metadata-<p>-sidecar.test.ts` is green, and
`node specs/krate-demo-phase19/evidence/check-phase19.mjs --only sidecarReviews,hints` has no problem for this plugin.

### T138 [P] — `CLAUDE.md` of four plugins, and the roadmap

**Files:** `plugins/{gradus,innexus,membrum,ruinae}/CLAUDE.md`; `specs/Krate-demo-roadmap.md` (two lines). **Proves:** FR-052, SC-025 `documents`.

A short presentation section each, as in `plugins/seraphis/CLAUDE.md`: files, special shapes, how the listing is written, where the sidecar is. In the roadmap's Phase 19 two dated corrections: Gradus has one `CScrollView`, the second hit is a comment; no build of this phase installs, so no plugin has to be unloaded.

**Gate of the group:** ORCH; NATIVE as in "Expected reds"; EVID by the tasks.

---

## G12 — Vorago green, and integration of the code (sequential)

### T140 — Vorago: bound and green

**Files:** as the common part of G9, for `vorago`. The nine points of G9. The baseline then holds `disrumpo` and `iterum` only. **Proves:** SC-001 to SC-003, SC-010, SC-017 (ON half) for Vorago. **Gate:** NATIVE, ORCH, TOOLING.

### T141 — Vorago: review of its sidecar

**Files:** new `EV/records/sidecar-review-vorago.md`; `plugins/vorago/demo/metadata.json`. As T134 to T137. **Gate:** ORCH.

### T142 — The CI job

**Files:** `.github/workflows/demo-ci.yml`. **Proves:** FR-049, FR-050; SC-027 is PENDING-CI. **Text:** plan 8.4.

The job `native-plugins-windows` with **four** legs, copied from `native-windows` as it is in the tree now, with the same pinned hashes and path filters; steps as plan 8.4 lists them, the exclusions in every comma part of the filter, the `# gate-all-ok:` reason on its line, `cmp` of the seed. `native-windows` gets no plugin of this phase; its filters reach the new shared, host and
fixture cases (confirm, quote the lines). `tools/hooks/guard-ci-gates.js`: confirm that its globs reach the new tests; no new command.

**Verify:** the YAML parses; `lint-serial-test-runs.js`, `lint-test-scope.js`, `lint-tidy-scope.js`, each with `--self-test`, exit 0. Written, **not pushed**. **Gate:** TOOLING.

### T143 — Vorago: CI leg and `CLAUDE.md`

**Files:** `.github/workflows/demo-ci.yml` (one line), `plugins/vorago/CLAUDE.md`. The leg of plan 8.4; the presentation section, and one sentence at the frozen interface set: the ON build, never published, adds the presentation interface by the user's ruling of `<date>`. **Gate:** TOOLING.

### T144 — `lanes.md` and the PENDING-CI list

**Files:** new `EV/lanes.md`. **Text:** plan 10, 0.1 (3), spec "Lanes"; form of `P18/lanes.md`.

Rules shared by the lanes: who runs them, repository root, Git Bash, exit codes, one at a time and alone, nothing installs, `clean-test-output.js` does not run until the last lane has passed, no private path, no media, the voice files are AI-generated and not used here. Then the order at both stops (T150, T170), and one entry per lane with
`| SC | Why a lane | What the user does first | First | Exact command | What it runs | Record | Pass | If it is red | Status |`:

| Lane | SC | Command from the repository root |
|---|---|---|
| O19 | 017 (OFF), 018, 022 (a) | `node specs/krate-demo-phase19/evidence/off-tree.mjs` |
| B19, per plugin | 020, 022 (b) | `node specs/krate-demo-phase19/evidence/lane-b19.mjs specs/krate-demo-phase19/evidence/projects/<p>/acceptance-<p>.json` |
| M19, per plugin | 015, 033 | `node specs/krate-demo-phase19/evidence/lane-m19.mjs <data> --manual`, then without, then `--snapshot` after a sidecar change |
| R19, per plugin | 016 | `node specs/krate-demo-phase19/evidence/lane-r19.mjs <data>`, then the same with `--judge`. **The user** unlocks the desktop, turns notifications off and leaves mouse and keyboard alone |
| A19 | 009 | `node specs/krate-demo-phase19/evidence/lane-a19.mjs` |
| S19 | 021 | `node specs/krate-demo-phase19/evidence/lane-s19.mjs` |
| CI | 027 | none; **the user** opens the roadmap's pull request |

After a red lane: a change under `plugins/`, `dsp/` or the host repeats B19 for the plugins it reaches; a sidecar change repeats M19 `--snapshot` and R19 of that plugin only.
**PENDING-CI:** SC-027: jobs `native-plugins-windows` (four legs, five with the yes), `native-windows`, `orchestrator-windows` of `demo-ci.yml`, and `build-windows` of `ci.yml`.

**Gate:** EVID (all).

### T145 — Slice 0 closed: checks of the code

**Files:** new `EV/records/slice-0.md`; `EV/test-edits.md`. **Proves:** SC-023, SC-024, FR-060; the closing task of slice 0.

1. `test-edits.md` equals `git diff -U0 <phase base>` for every test file that existed at the base; rows from [P] notes are in it.
2. `git diff --name-only <phase base>` lies in rule 1's fence.
3. The eleven lints of SC-023, `lint-plugin-presentation.js --self-test`, `lint-test-scope.js`, `lint-tidy-scope.js`, `lint-wallclock-tags.js`: exit 0, no baseline grew.
4. `node --test "specs/krate-demo-phase19/evidence/*.test.mjs"`, `node specs/krate-demo-phase19/evidence/unchanged-outputs.mjs`.
5. clang-tidy with `-Target shared` and `-Target krate-demo`: 0 warnings.
6. `slice-0.md`: one row per shared SC (005, 011, 012, 014, 024, 026, 028 to 030, 032, 033, and 013, 023 as far as shared) with the last line of its proof; what waits for a lane.

Nothing that passed on the same code is run again: a gate line from this group counts. **Gate:** ORCH, TOOLING.

---

## G13 — First stop: bundles, metadata, OFF tree (sequential)

### T150 — Look for the results of O19, B19 and M19

**Files:** new or rewritten `EV/records/stop-a.md`. **A planned stop.** The task looks at files and starts nothing.

For each plugin of `plugins19(ruling)` that `EV/held.md` does not name:
- `EV/records/lane-b19-<p>/result.json` passed, for the commit whose build inputs are those of HEAD;
- `EV/projects/<p>/manual.html`; `EV/projects/<p>/records/lane-m19/result.json` and `onsets.json` passed; the snapshot and its README in `tests/fixtures/demo-files/<p>/`, committed;
- every preset below the bar is named in `exceptions.md` and in its own description; the snapshot is newer than the last sidecar change;
- Innexus: the measured time, and `settleMs` at least three times it;
- `EV/phase19-data.test.mjs` is green and does not skip this plugin.

And once: `EV/records/lane-o19/result.json` passed. **Anything missing: return `blocked`** with the exact command of `lanes.md` for each missing point. All there: write `stop-a.md` with file and hash per point, and the size of each catalog against the largest older one (K1).

**What the main loop does at this stop** (part of `lanes.md`):
1. Commit the code; `rules.ts`, `FORMAT.md` and `AUTHORING.md` in one commit. Run O19.
2. Per plugin: B19; M19 `--manual`; M19.
3. M19 exits 1 because of the bar: **ask the user.** Nothing is lowered. Otherwise: slow presets into their descriptions and `exceptions.md`, `settleMs`, `audibleWindowMs` 0 where the check per note fails, the line of `onsets.json` in the sidecar review. Then the sidecar test, a commit, M19 `--snapshot`, a commit.
4. A plugin that cannot go on is written into `EV/held.md`.
5. One dated line below this paragraph, then resume with `retry_tasks: ["T150"]`, `retry_epochs: {"G13": 2}` and all earlier retry arguments.

**Gate:** none.

---

# Examples, recordings, closing

## G14 — Examples and smoke demos [P]

**Part of each task of this group.** First look: the plugin is not in `EV/held.md`, its snapshot is committed (otherwise return done, "held back"). The file set comes from the committed catalog: `action-<type>[-<action>].json` for each action kind that it offers, as in Phase 18's folder. IDs only from the catalog. Each file validates with 0 errors, 0 warnings and 0
review items.

**The examples task:** test first `tests/unit/authoring-examples-<p>.test.ts` (set of files, each file, on `example-checks.ts`) and `tests/unit/authoring-pack-<p>.test.ts` (the unchanged `export-pack` into a temporary folder; the pack's catalog has the plugin's families and conditions). The set is asked without `walkthrough.json`, whose test is the other task's; the pack test
copies the examples it finds. Red: the folder does not exist, by an assertion. Then the files. An action on a conditional element sets its parameter first.

**The walkthrough task:** test first `tests/unit/authoring-walkthrough-<p>.test.ts`: every item of FR-044, the plugin's own included, on the compiled walkthrough; one or two segments, 15 to 45 s; no `open` of a preset browser (plan 3.15); narration texts, no voice files. Then `authoring/examples/<p>/walkthrough.json`, and `EV/projects/<p>/lane-data.json` `judgeFrames` with its segment IDs. After
a set of a parameter that cannot be automated, every value that a later action needs is set again.

**Files, examples task:** new `authoring/examples/<p>/action-*.json`, new `tests/unit/authoring-examples-<p>.test.ts`, `tests/unit/authoring-pack-<p>.test.ts`. **Files, walkthrough task:** new `authoring/examples/<p>/walkthrough.json`, `tests/unit/authoring-walkthrough-<p>.test.ts`; `EV/projects/<p>/lane-data.json`. **Proves:** SC-013, SC-031. **Gate:** ORCH.

### T160 [P] — Gradus: examples

With the first `action-presentation-scroll_to.json` of a product plugin. The audition voice is switched on wherever a note is played.

### T161 [P] — Gradus: smoke demo

Audition voice on; Source Mode Sequencer; pitch and rest steps set so that the roll holds a phrase; `scroll_to` to an octave that is out of view at the start; that octave highlighted.

### T162 [P] — Innexus: examples

Both tests run twice, without and with a start preset in the run configuration. Every condition that a file uses is set in the file itself.

### T163 [P] — Innexus: smoke demo

A factory preset is loaded after the start preset, and is heard; `envelope_overlay` is the popup. The test runs with and without the start preset.

### T164 [P] — Membrum: examples

Pad parameters by their instance IDs; Selected Pad with `set_parameter`, and UI Mode set again after it.

### T165 [P] — Membrum: smoke demo

UI Mode changed and an element of the new mode highlighted; another pad selected; UI Mode set again before the next element that depends on it; `envelope_overlay` as the popup.

### T166 [P] — Ruinae: examples

A type is set before one of its controls is used. A dropdown entry is only selected.

### T167 [P] — Ruinae: smoke demo

Two main tabs, and one conditional element after its type was set.

### T168 [P] — Vorago: examples

Only with the yes. Long notes, so that they are heard.

### T169 [P] — Vorago: smoke demo

Only with the yes. Two pages.

---

## G15 — Second stop: the recordings (sequential)

### T170 — Look for the results of R19

**Files:** new or rewritten `EV/records/stop-b.md`. **A planned stop**, as T150.

For each plugin that is not held: `EV/records/lane-r19-<p>/result.json` passed, for the committed walkthrough and snapshot (hashes); every line of `judgement.md` says yes; for Gradus the frames of the scrolled octave and of two step markers are named. **Missing: return `blocked`** with the command, and with what the user does first.

**What the main loop does:** commit the examples; ask the user for the desktop (unlocked, notifications off, hands off, about one minute of recording per plugin plus start and checks); run R19 for one plugin after another; judge the frames; a "no" is a defect, not a matter of taste. Commit the records, add a dated line here, resume with `retry_tasks: ["T170"]`,
`retry_epochs: {"G15": 2}` and all earlier retry arguments.

**Gate:** none.

---

## G16 — One closing task per plugin slice [P]

**Part of each task.** **Files:** new `EV/records/slice-<p>.md`. **Proves:** FR-060, SC-035. One row per SC with a clause for this plugin: 001 to 004, 006 to 010, 013, 015 to 022, 025, 030, 031 as far as they apply: `| SC | Proof (test, file, record) | Result line, copied | State |`. State is `met`, `open: lane <id>`, `pending-ci` or `held: <lane>`. The numbers are
copied from logs and records, never from memory, and nothing that passed is run again. `check-phase19.mjs --only` for `sidecarReviews`, `hints`, `identifierReviews`, `noPrivatePaths` has no problem for this plugin. Exceptions of this plugin are resolved or deferred, or are named as open. A slice closes without the others. **Gate:** EVID.

### T180 [P] — Gradus slice closed

### T181 [P] — Innexus slice closed

With the measured settling time and `settleMs`.

### T182 [P] — Membrum slice closed

### T183 [P] — Ruinae slice closed

With the size of the catalog and what was done about it (K1).

### T184 [P] — Vorago slice closed

Without a yes: `slice-vorago.md` says that the slice was left out by FR-059, with the date of the question.

---

## G17 — Closing integration (sequential, last group)

### T190 — Exceptions and the statements for compliance

**Files:** `EV/exceptions.md`; new `EV/compliance-statements.md`. **Proves:** FR-046, FR-047, FR-053.

- Every row of `exceptions.md` is `resolved` with its evidence, or `deferred` with a reason and the phase or decision that takes it up. The task compares the notes of all tasks with the list. E12 follows the ruling. E2, E4, E7 and E8 cite the lane records.
- `compliance-statements.md`: the four statements of FR-053, word for word ready for `compliance.md`: `scroll_to` proved on Gradus; add. §14.6 item 1 closed, on which basis, and that no single plugin has all eight element types; Phase E open until Phase 20; the deferred exceptions. The comply step copies them into `compliance.md`, which is the file that `check-phase19.mjs` reads (T061).

**Gate:** EVID.

### T191 — Closing checks, PENDING-CI and deferred lanes

**Files:** new `EV/records/closing.md`. No source change; a red is fixed by the closing gate's fixer in the file that owns it.

Run and quote the last line of each, unless the same code passed it already:
1. `node specs/krate-demo-phase19/evidence/unchanged-outputs.mjs`; `node --test "specs/krate-demo-phase19/evidence/*.test.mjs"` with `source-off.test.mjs` (SC-019) and 0 skipped plugins, or only Vorago without the yes.
2. `node specs/krate-demo-phase19/evidence/check-phase19.mjs`: only `compliance` may be red here, because the comply step writes that file.
3. The lints `lint-serial-test-runs.js`, `lint-test-scope.js`, `lint-tidy-scope.js`, `lint-odr.js`, `lint-plugin-editor-baseline.js`, `lint-plugin-state-paths.js`, `lint-audio-thread-allocations.js`, and the rest of SC-023; `lint-plugin-presentation.js` with exactly the baseline of SC-002.
4. clang-tidy for the changed files with `-Target shared`, `gradus`, `innexus`, `membrum`, `ruinae`, `krate-demo`, and `vorago` with the yes: 0 warnings.
5. `test-edits.md` is exact; the changed files lie in rule 1's fence.
6. **PENDING-CI:** SC-027, with its jobs, copied from `lanes.md`.
7. **Deferred lanes, not run by any agent,** each with its command from `lanes.md`: A19 and S19; again O19 and B19 when a file under `plugins/`, `dsp/` or the host changed after their records.
8. What the main loop still commits together. The scratch folders of the agents below `F:/tmp/krate-demo-phase19/` are gone, each deleted by the task that made it; the projects of the lanes and both build trees are still there.

**Gate:** the closing gate, all lanes, with `lint-odr.js` and clang-tidy. Expected reds: none.

---

## Notes for the comply step

- `compliance.md` takes the statements of T190. Until the lanes have run: SC-009 and SC-021 are `pending-lane`, SC-027 is `pending-ci`. SC-015, 016, 017 (OFF half), 018, 020 and 022 are read from the lane records, for the commit they name.
- No row passes on a script's unit tests alone: the tests prove the rules, the lane's record proves the claim.
- SC-001 for Gradus needs `scroll.in_view` in the list of checks that ran; an absence of findings is not enough.
- Without the user's yes for Vorago, "five plugins" means the other four (FR-059), the seeds stay seven, and SC-034 is met by the empty diff.
- 3740 of Gradus is mapped as a read-only entry on the plan's assumption (plan 13, question 2), unless the user said otherwise.
- The stage must not run the workflow's cleanup while a lane of Phase 18 or of this phase is open (plan 0.1).
- Deferred, not dropped: E10 (MIDI output, the user decides), E13 (sideways scrolling inside the MIDI Delay lane), E14 (sidechain, Phase 20).
