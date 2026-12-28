# Tasks: Krate Demo Phase 20, Effect Plugins and the Audio Input Source

**Spec:** `specs/krate-demo-phase20/spec.md` (DS1 to DS14, FR-001 to FR-055, SC-001 to SC-034, X1 to X9).
**Plan:** `specs/krate-demo-phase20/plan.md` (0.2 corrections C1 to C9, 0.3 amendments A1 to A3, 3 modules, 4 contracts, 5 errors, 7 tests, 8 build and order, 9 plugin side, 10 lanes, 11 safety, 12 K1 to K14, 13 PD1 to PD16).
**Roadmap:** `specs/Krate-demo-roadmap.md`, "### Phase 20".
**Date:** 2026-12-27. **Branch:** `feat/krate-demo`. HEAD at writing: `84b90fbc3`.
**Status:** DRAFT task list. Nothing is implemented, built or run. **Platform:** Windows only.

**THE APPLICATION CONTAINS NO AI:** no model call, no speech service, no MCP server, no network call. A task that would add one is defective.

---

## How to read this file

- Groups run in order. A group marked **[P]** runs its tasks at the same time. Each of its tasks creates new files, or edits an existing file (or a placeholder of this phase) that is no barrel, index, configuration, schema, shared
  test helper, entry or workflow file and that no other task of the group touches. File lists are pairwise disjoint within a [P] group. This is the reading of [P] of Phases 12, 14 to 19, 22 and 23.
- **Every edit of a shared file is in a sequential group:** contract schemas, `package.json`, the three lists of contract folders, `src/*/types.ts`, host headers and CMake lists in G3; the plugins' controllers and CMake lists in G4; `rules.ts`, `limits.ts`, `FORMAT.md`,
  `AUTHORING.md`, `GUIDE.md` and the CLI's command table in G7 and G9; helper and probe headers in G9; the lint baseline in G14; the CI jobs in G20. One sentence each of `FORMAT.md` and `AUTHORING.md` is T124's alone in G11.
- Each task is the executor's binding instruction. Where it names a section of `plan.md`, a PD or an SC row, **that text binds the task as if copied here**, as amended by "Corrections to the plan". Every clause of an SC row that a task proves is an assertion.
- **Canonical order: failing test → implement → zero warnings → tests pass.** This phase has no probe task under `apps/krate-demo/probes/`, so there is no exemption.
- Short names. Paths without a prefix are below `apps/krate-demo/`. `H/` = `plugins/shared/src/presentation/helper/`, `ST/` = `plugins/shared/tests/`, `TH/` = `tests/test_helpers/`, `EV/` = `specs/krate-demo-phase20/evidence/`, `P17/`, `P18/`, `P19/` = the
  `evidence/` folders of those phases, `VG/` = `extern/vst3sdk/vstgui4/vstgui/`. `<p>` = a plugin's folder name, `<P>` = its class name. In a command the path is written out.
- **Find code by name, never by line number** (FR-053). Phases 25, 22, 23 and 19 have moved the numbers of plan and spec. Names that the plan marks (P19), (P22), (P23) or (P25) are looked up in `EV/base-check.md` first.
- **No `editor.uidesc` change** (so no XSLT), no new C++ test executable, no npm package, no new CMake option, no schema version. A task that finds it needs one STOPS AND SURFACES.
- Never commit, never push, never trigger CI. The main loop commits; the user opens the one roadmap pull request.

### Preconditions the main loop meets before the build stage

1. Phases 25, 22, 23, 27 and 19 are built (Phase 27 was planned after this list; T001 also reads `specs/krate-demo-phase27/evidence/moved-names.md`), and Phase 19 is closed, with or without Vorago (plan 0.1). T001 checks it.
2. **Met on 2026-12-27.** **The user has answered questions 2 to 4 of plan 13, and `spec.md` holds the amendments A1 to A3** (plan 0.3, word for word where it gives the words). Best before the stage starts: T090 stops the stage when one is missing. **No agent of this phase writes an answer into `spec.md`.**
3. `node tools/clean-test-output.js --apply` does not run before the last lane of this phase has passed. It would delete `F:/tmp` and the build trees.
4. Spec, plan and this file are committed. `git status --porcelain -- apps/krate-demo plugins dsp tests tools` is empty. `apps/krate-demo/node_modules` exists.
5. No two phase workflows run in this working tree at the same time.

### Dispatch instructions (read before converting this file into groups)

- **`native_targets`:** `["krate_presentation_helper", "krate_demo_host", "KrateDemoFixture"]`. **Never a plugin bundle target.**
- **`test_targets`:** `["krate_demo_host_tests", "shared_tests", "krate_demo_fixture_tests", "plugin_tests", "disrumpo_tests", "profundum_tests", "seraphis_tests", "gradus_tests", "innexus_tests", "membrum_tests", "ruinae_tests"]`, and `"vorago_tests"` when Vorago has the API. `approval_tests` is not on
  the list: no source it compiles changes in the ON tree's gates, and lane O20 runs it.
- **`plugins_touched`:** `["iterum", "disrumpo"]`.
- **`args.gate_prefix`:** `node specs/krate-demo-phase20/evidence/test-profile.mjs` (T010 writes it before the first native gate).
- **`args.build_tree.dir`:** `build/krate-demo-probes`; `configure`: the ON command of plan 8.2, word for word.
- **`parallel=true`:** G2, G5, G6, G10, G11, G13, G15, G17, G19. **Sequential:** G1, G3, G4, G7, G8, G9, G12, G14, G16, G18, G20.
- **Gate per group:** G1, G2: none (EVID by the tasks). G3: ORCH, NATIVE (host). G4: NATIVE. G5: ORCH, NATIVE (host). G6: NATIVE (host), ORCH. G7: ORCH. G8: none. G9: NATIVE, ORCH. G10: NATIVE. G11: NATIVE, ORCH. G12: NATIVE, ORCH, TOOLING. G13: ORCH, NATIVE. G14: NATIVE, ORCH, TOOLING.
  G15: ORCH. G16: none. G17: ORCH. G18: none. G19: none (EVID). G20: the closing gate, every lane with `lint-odr.js` and clang-tidy. Reds that are allowed: "Expected reds, by gate".
- **No gate lane reaches files under `specs/`.** A task that writes or changes an evidence script runs lane EVID itself and quotes the last lines.
- **Planned stops** (the task returns `blocked`): T001; T030 and T031 when a parameter number differs; T090 for the amendments; T180 and T200 for lanes. **Resume so that the task runs again:** the main loop adds one dated line at the end of the task's section, then starts the stage with
  `resumeFromRunId`, `args.retry_tasks: ["T090"]` and `args.retry_epochs: {"G8": 2}` (T001: `"G1"`; T03x: `"G4"`; T180: `"G16"`; T200: `"G18"`), **with all earlier retry arguments repeated**. `args.unblock` would count the cached answer as done without looking again.
- **Holding one plugin back.** The main loop names it in `EV/held.md` (`| Plugin | Waits for | Since | Why |`). The later tasks of that plugin return done with "held back" and change nothing; the other plugin and the shared work go on (FR-052). Taking up a held plugin later runs every agent call
  after its first retried task again, because the workflow's cache is a chain. So hold only what cannot be answered soon.
- Any task also stops when it needs a frozen signature changed, an assertion removed, a path outside rule 1, or a ruling that neither spec nor plan holds.

### Rules every task obeys (a task that breaks one is defective)

1. **Scope fence.** Only these paths change:
   - `contracts/{audio-input,demo-file,plugin-metadata,catalog,project,execution,host-protocol}/**`; `src/{input,narration,project,validator,metadata,authoring,engine,host,capture,cli}/**`; `package.json` (the script `test:contracts` only); `authoring/{FORMAT,AUTHORING}.md`, `GUIDE.md`;
     `authoring/examples/{iterum,disrumpo}/**`, `authoring/examples/example-input.json`; `tests/**`; the snapshot folders `tests/fixtures/demo-files/{iterum,disrumpo}/` (written by lane M20 only);
   - `host/{CMakeLists.txt,src/**,tests/**}`; `fixture-plugin/tests/**`;
   - `H/**`; `ST/CMakeLists.txt` and the presentation files of `ST/`; `TH/presentation_*`;
   - per effect: `src/controller/presentation_*`, `src/ui/presentation_adapter.*`, the controller's `.h`/`.cpp` **inside `#if KRATE_PRESENTATION_API` only**, `CMakeLists.txt` and `tests/CMakeLists.txt` **inside `if(KRATE_PRESENTATION_API)` only**, `tests/unit/presentation/**`,
     `tests/data/presentation-schema.r1.txt`, `demo/metadata.json`, `CLAUDE.md`;
   - `specs/krate-demo/contracts/{presentation-api,presentation-implementers-guide}.md`; `specs/krate-demo-phase20/evidence/**`; `specs/Krate-demo-roadmap.md` (the three lines of FR-045); `tools/lint-plugin-presentation-baseline.json` (shorter only); `tools/hooks/guard-ci-gates.js` (one list);
     `.github/workflows/demo-ci.yml`; `.gitattributes` (one block).

   **Never:** a processor, parameter registration, state, preset, `plugin_ids.h`, `resources/`, `version.json` or `CHANGELOG.md` of any plugin; `AnimatedExpandController`, `ModPanelToggleController`, `NodeSelectionController`; any other plugin (their tests run, unchanged); `dsp/`; `plugins/shared/src/ui/`;
   `presentation_contract.h`, the codec, `contracts/presentation/`; `fixture-plugin/src/`; `src/assembly/`; the lock files; `tsconfig.json`, lint and vitest configurations; another phase's folder; `.claude/`; any lint; `spec.md` and `plan.md`.
2. **No file includes, imports or tests code of `plugins/vorago/`** (FR-052). Whether Vorago is on the lint baseline changes only what T221 records.
3. **Never the user's real setup.** Tests use the fixture, the host's test double, invented plugins, or an effect's controller and processor built in process. Settings go to a redirected folder (`TH/scoped_settings_dir.h`), preset folders to temporary ones, files to a temporary directory. Never a system VST3
   folder, `ProgramData`, `Documents`, the user's settings, a visible window, the desktop, a recorder, real FFmpeg or the network in a gate. Tests that need a real host lie in `tests/host-real/`, those with real FFmpeg in `tests/narration-real/`; both are opt-in and off by default.
4. **No test and no script writes a Windows setting,** and no test reads the one for animations: it uses the seam of T031 (FR-035).
5. **Never a lane of the main loop:** no plugin bundle build, pluginval, `tools/gen-screenshots.js`, recording, authoring trial, voice file, CPU lane, CI. The task writes the script, tests its rules on planted data, and returns done with "deferred to the main loop at close: run `<script>`". The same for any
   measurement longer than about five minutes.
6. **One heavy job at a time:** builds with `--config Release -- -m:2 /nr:false`, gates through `tools/run-gate.js --share 4`, clang-tidy with `-Jobs 4`. No tool call longer than 270 s: a longer build runs in the background with a log in the task's scratch folder.
7. **What a [P] task may run:** no C++ build, no `npm ci`. From `apps/krate-demo`: `npx tsc --noEmit -p tsconfig.json` (it judges only its own files), `npx eslint --max-warnings 0 <own files>`, `npx vitest run <own tests>`; and lane EVID on its own scripts. In a sequential group a task may make one capped build
   of the test program it changes and run its own cases by name, through the profile wrapper.
8. **Red first.** Each new case is seen red before the implementation, and the red is quoted. A C++ case written in a [P] group is seen red by that group's gate. Where the code is there already, the task shows the red with a planted wrong input and says so.
9. **Test edits.** No assertion is dropped, loosened or skipped. Each line removed or changed in a test file that exists at the phase base gets a row in `EV/test-edits.md` (`| File | Removed lines | Reason |`, the number that `git diff -U0 <phase base>` counts). Allowed are the edits of plan 7.3. Any other stops the task.
   In a [P] group a task gives its row in its notes, and the next sequential task writes it. T130 and T222 check the whole list.
10. **The document moves in the task that moves the schema or the rule** (plan 4.2). `format-doc.test.ts` and `authoring-doc.test.ts` are green at the end of **every** group. When `FORMAT.md` or `rules.ts` changes, `npm run pin:reports` runs in the same task, and the main loop commits them together.
11. **Without the new members nothing changes** (FR-008): an absent member stays absent in snapshot, catalog, manifest, log and report. No `contentHash` moves. A committed snapshot is never made again for an older plugin (FR-016).
12. **Exceptions first.** A need that the shared parts do not serve gets its row in `EV/exceptions.md` **before** the change (FR-049). A resolution is never code that asks which plugin is running.
13. **No special case.** No name and no element or parameter identifier of a real plugin in `src/`, `contracts/`, `host/src/`, `H/`, `TH/`, `FORMAT.md`, `AUTHORING.md` or an evidence script (the list of data files in `lane-common.mjs` excepted). Texts use the invented plugin.
14. **Threads.** The host's player allocates nothing, locks nothing and opens nothing. Files are read on the host's UI thread before a run. Nothing of the Presentation API runs on, waits for or blocks the audio thread, sends a host edit, or changes a parameter that the processor uses. No screen coordinate leaves the plugin and
    its tests. Nothing generates mouse or keyboard input.
15. **Function names** in `H/`, adapters and controller blocks avoid `begin, end, find, start, stop, open, close, apply, reset, process, update, send, publish`: `tools/lint-audio-thread-allocations.js` resolves an unknown call by its name alone. A hit is answered with another name, never with a baseline entry.
16. **ODR.** Before a new class or struct: `git grep -nE "(class|struct) <Name>\b" -- dsp plugins apps tests`; quote the result. Plugin code lies in the plugin's own namespace, helper code in the helper's, host code in `Krate::DemoHost`. (At writing `LoadedInput`, `InputPlayer`, `InputPlay`, `InputRequest` and `SwitchRun` have no hit.)
17. **C++ test files** follow `plugins/seraphis/tests/unit/presentation/`: `#if KRATE_PRESENTATION_API` around the file, the unity wrapper of `cmake/KrateTestUnity.cmake`, tags `[<p>][presentation]` plus `[ui]` and `[lifecycle]` where they fit. No case waits for a fixed time: `pumpUntil`. No case asserts a duration of an animation,
    so none carries `[wallclock]`. A case over 15 s is split, never thinned out. Hidden cases have `[.]` and a tag of their own.
18. **Evidence scripts:** ES modules for Node 24, built-ins only (and the application's modules through `loadApp`), nothing runs on import, no stdin, no socket. Each exports its pure functions and `main(argv, seams)`. Exit 0 = passed, 1 = a check failed or a judgement is open, 2 = usage or a failed precondition with nothing started.
    The last line names the check. Tests: `fs.mkdtempSync`, that folder deleted by its full name.
19. **Scratch** is a new folder of the task's own below `F:/tmp/krate-demo-phase20/`, deleted by its full name. No wildcard delete, no delete of a file the task did not create.
20. **Private data and media.** No committed file holds a user name, a machine name, or an absolute path of a user folder or a demo project. No sound file and no recording enters the repository: a test makes its samples.
21. **Zero warnings** in every compiler, eslint, tsc and clang-tidy run. A suppression needs a one-line reason.

### Lanes (referenced by every task)

- **ORCH**, from `apps/krate-demo`: `npm run typecheck`, `npm run lint`, `npm test`, `npm run test:contracts`, `npm run check:no-ai`, `npm run check:plugin-names`; `node --test apps/krate-demo/host/tests/*.test.mjs` when the host changed.
- **NATIVE:** capped build of the reached test programs, host and fixture in the ON tree, 0 warnings (`tools/check-build-warnings.js`), then through the profile wrapper `node tools/run-gate.js --share 4 --bin build/krate-demo-probes/bin/Release --filter "<filter>" <exe> ...`. After a helper or probe change the programs of the
  other plugins run with `[presentation]~[.]~[long]` and the timing exclusions only.
- **TOOLING:** the lints and clang-tidy that a task names.
- **EVID**, run by the task itself from the repository root: `node --check <script>` and `node --test <its .test.mjs>`; all: `node --test "specs/krate-demo-phase20/evidence/*.test.mjs"`.
- **Main loop or user only:** O20, B20, M20, M20 `--null`, R20, A20, S20, CI. T173 registers them.

### Corrections to the plan made in this list (binding; every assertion of plan section 7 is kept)

1. **`semantic-input.ts` is taken.** Plan 3.3 calls the module of the input rules `src/validator/semantic-input.ts` "new", but a file with that name holds the input types of all rule families today. The module is `src/validator/audio-input-rules.ts`, its test `tests/unit/audio-input-rules.test.ts`. It gives its own closed union
   `InputProblem`, and `semantic.ts` turns that into findings, as `presentation-walk.ts` and `semantic-host.ts` do. So it can be written before the rule names exist.
2. **`quality.test.ts`** of plan 7.1 row 008 is the present `tests/unit/validator-quality.test.ts`.
3. **The scaffolds and parameter numbers of both effects come early** (G4), before the amendments. They hold no element, no cover and no settle time, so nothing in them depends on A1 to A3. Disrumpo's identifier review does depend on A3 and waits (T113).
4. **One stop asks for all three amendments** (T090), after all shared work that needs none of them. A missing A2 always stops: both effects need the helper's covers. A missing A1 or A3 can be passed over only by holding Disrumpo in `EV/held.md`.
5. **S1's contracts take the sidecar schema along** (plan 8.6 has it in S4 a). No author reads it, and it frees the generator's modules for a [P] group.
6. **The host's cases lie in two files,** `input_test.cpp` (loading, playing) and `input_refusals_test.cpp` (refusals, stopping, queue), so that two agents can write them. Case names are the plan's.
7. **The helper is written by file, not by behaviour** (plan 8.6: one after another): the headers are frozen in T100, the reds come in one [P] group, the four modules in the next. The guide, PD20 and the two sentences on highlights under a cover are one task of the **same** group (T124), so no gate sees the behaviour without its
   text. The checklist rows that name Disrumpo's tests come with T172.
8. **Both effects are written side by side and bound one after another,** Iterum first (PD11 keeps its sense: it proves the input without panels). Each keeps its closing task.
9. **`off-tree.mjs` is a main-loop lane, "O20",** as O19: it builds two trees and runs whole suites, far over five minutes. It proves the OFF half of SC-021. The named cases in the ON tree are run by the binding tasks.
10. **Two lane stops** (T180, T200) instead of three per plugin: first O20, B20 and M20; then, after examples and smoke files, M20 `--null` and R20 in this order. `lane-r20.mjs` itself refuses to start without a passing null record for the same smoke file and snapshot.
11. **The null test is a module of its own,** `EV/m20-null.mjs`, called by `lane-m20.mjs <data> --null`.
12. **Preset texts are written beside the sidecar,** in `EV/projects/<p>/sidecar-presets.json`, and merged by the binding task. 101 and 120 descriptions would otherwise hold back every other statement.
13. **Iterum has no event input,** and the host refuses a note there (`no event input bus`, `host/src/schedule.cpp`). Its "notes only" take of M20 is a take with neither notes nor input, and the record says why.
14. **The review of a sidecar is a task of its own,** done by another agent than the one that wrote it (P19).
15. **`EV/projects/<p>/parameter-list.json`** is written by the hidden case `<P>_WriteParameterList`. Review, texts and sidecar all read this one file (P19).

### Expected reds, by gate

| After | Red and expected | Anything else red |
|---|---|---|
| G1 to G4 | none | a defect |
| G5 | by assertion, in a program that compiles: the new cases of T050 and T051 in `krate_demo_host_tests` | a defect; also every compile error |
| G6 to G9 | none | a defect |
| G10 | by assertion: the new cases of T110 and T111 (`shared_tests`) and T112 (`krate_demo_fixture_tests`) | a defect |
| G11, G12 | none | a defect |
| G13 | in `plugin_tests` and `disrumpo_tests` only: compile errors and red `[presentation]` cases **in the files of T140 to T152**; and the two `metadata-<p>-sidecar.test.ts` on the missing preset texts. The gate fixes nothing there; G14 does | a defect |
| G14 | none for the plugin whose task has run | a defect |
| G15 to G20 | none | a defect |

### Dependency overview

```
G1       T001 base check, exceptions, phase base                                              (planned stop)
G2  [P]  T010 test profile · T011 lane helpers · T012 lane input
G3       T020 contracts, folder lists → T021 project kind → T022 TypeScript surface → T023 host surface
G4       T030 Iterum · T031 Disrumpo: scaffold, parameter numbers, animation seam             (stop if a number differs)
G5  [P]  T040 decode · T041 measure · T042 record · T043 frames, input rules · T044 kind, not offered · T045 selector, resize refusals
         T046 selector in the view model · T047 snapshot comparison · T048 host adapter · T049 sound spans
         T050 T051 host reds
         scripts: T052 B20 · T053 M20 · T054 null · T055 R20 · T056 S20, A20 · T057 O20 · T058 unchanged, source-off · T059 check · T060 data
         T061 Iterum identifier review
G6  [P]  T070 loader, player · T071 schedule, ledger · T072 process loop · T073 session, configuration
G7       T080 generator, view, catalog + texts → T081 import-input + GUIDE → T082 play_input, rules + texts → T083 pack → T084 resize rule
         → T085 time added during a play → T086 binding of the verdict → T087 compile, pieces → T088 segment, run, log
G8       T090 look for A1, A2, A3                                                             (planned stop)
G9       T100 helper surface → T101 probe surface → T102 settle times (A1)
G10 [P]  reds: T110 covers, resizing · T111 timed panels · T112 fixture negatives · T113 Disrumpo identifier review (A3)
G11 [P]  T120 bindings · T121 editor · T122 provider · T123 probe · T124 guide, PD20, author's sentences
G12      T130 the other plugins unchanged; the shared part closed
G13 [P]  Iterum T140..T144 · Disrumpo T145..T153
G14      T160 Iterum → T161 Disrumpo bound → T162 Disrumpo panels, covers, conditions
G15 [P]  T170 T171 sidecar reviews · T172 CLAUDE.md, roadmap, checklist · T173 lanes.md
G16      T180 look for O20, B20, M20                                                          (planned stop)
         --- main loop: commit; O20; per plugin B20, M20, corrections, M20 --snapshot; commit; resume ---
G17 [P]  T190 T191 Iterum examples, smoke file · T192 T193 Disrumpo examples, smoke files
G18      T200 look for M20 --null and R20                                                     (planned stop)
         --- main loop: commit; per plugin M20 --null, R20 with the user, judgement; commit; resume ---
G19 [P]  T210 Iterum slice closed · T211 Disrumpo slice closed
G20      T220 CI legs → T221 exceptions, statements → T222 lints, PENDING-CI, lanes.md, closing checks
         --- main loop: commit; A20, S20; the user: CI ---
```

### SC → task map

| SC | Test or red case | Implemented by | Proven by |
|---|---|---|---|
| SC-001 | (a) T050; (b), (c) T054 (rules) | T070, T072 | (a) NATIVE; (b), (c) lane M20 `--null` |
| SC-002 | T050 | T070 to T072 | NATIVE |
| SC-003 | T023 (source rules), T051 | T070, T072 | NATIVE, ORCH |
| SC-004 | T051 | T070 to T073 | NATIVE |
| SC-005 | T020, T021, T080, T082, T102 | the same | ORCH |
| SC-006 | T040 to T042, T081 | the same | ORCH; (b) `npm run test:narration`, run by T081 |
| SC-007 | T086, T088 | the same | ORCH |
| SC-008 | T043, T082, T084, T085, T087, T102 | the same | ORCH |
| SC-009 | T058 | rule 11 | EVID, T130, T222 |
| SC-010 | T080 to T085, T102; T190, T192 (packs) | the same | ORCH |
| SC-011 | T044 to T046, T080, T083, T102 | the same | ORCH |
| SC-012 | T048, T049, T087, T088, T102 | the same | ORCH |
| SC-013 | T110 to T112 | T100, T101, T120 to T123 | NATIVE |
| SC-014 | T150 | T031, T148, T162 | NATIVE |
| SC-015 | T160, T161 | T123, the plugin's G13 tasks | NATIVE |
| SC-016 | the lint | T160, T161 | TOOLING, T221 |
| SC-017 | T142, T149 | tables | NATIVE |
| SC-018 | T142, T149, T151 | sidecar tasks, T160, T162 | NATIVE |
| SC-019 | T150 | T147, T148 | NATIVE |
| SC-020 | T143, T152; T190 to T193 | the same | ORCH |
| SC-021 | existing cases; T057, T058 (rules) | rule 1 | T160, T161 (ON); lane O20 (OFF); EVID |
| SC-022 | T053, T054 (rules); `metadata-<p>.test.ts` | sidecar tasks | lane M20 |
| SC-023 | T055 (rules) | T191, T193 | lane R20 |
| SC-024 | T052 (rules) | T173 | lane B20 |
| SC-025, SC-026 | T056 (rules) | every C++ task | lanes S20, A20 |
| SC-027 | the lints, clang-tidy | every task | T130, T160 to T162, T222 |
| SC-028 | existing case | rule 14 | ORCH |
| SC-029 | T059 | T172, T221 | T222 |
| SC-030 | none possible | T220 | PENDING-CI |
| SC-031 | existing cases | T120 to T123 | T130 |
| SC-032 | T150 | T121, T148 | NATIVE |
| SC-033 | T047 | T047 | ORCH; CI |
| SC-034 | T085, T087, T088 | the same | ORCH |
| FR-056 (after A1) | T102 | T102 | ORCH, lane R20 |

**FR → task.** FR-001, 002: T040 to T042, T081. FR-003: T020, T042. FR-004: T021, T086, T088. FR-005, 006: T043, T082. FR-007: T082. FR-008: rule 11, T058. FR-009: T080 to T085. FR-010: T020, T073. FR-011, 013: T044, T080. FR-012: T080, T143, T152. FR-014: T080, T083. FR-015: T045, T046, T080.
FR-016: T047. FR-017: T045, T080, T084. FR-018 to 022: T023, T050, T051, T070 to T073. FR-023, 024: T048, T049, T087, T088. FR-025: T086, T088. FR-026: T111, T121, T122. FR-027: T110, T120. FR-028: T110, T121. FR-029: T101, T112, T123. FR-030: T130. FR-031, 032: G4, G13, G14. FR-033: T061, T140 to T142.
FR-034 to 037: T113, T145 to T151. FR-038, 039: T143, T144, T152, T153, T170, T171. FR-040: T113, T151, T152, T162. FR-041: sidecar tasks. FR-042: T053, T143, T153, T180. FR-043: T083, T190, T192. FR-044: T191, T193. FR-045: T124, T172. FR-046, 047: T057, T058, T052. FR-048: rule 13. FR-049: T001, T221.
FR-050: T010, T220. FR-051: T221. FR-052: rule 2, T090. FR-053: T001. FR-054: T085, T087. FR-055: T041, T042, T081.

---

# Shared part

## G1 — Start (sequential)

### T001 — Base check, phase base, list of exceptions

**Files:** new `EV/records/start.md`, `EV/base-check.md`, `EV/exceptions.md`, `EV/test-edits.md`; `.gitattributes`. **Proves:** FR-053, FR-049's start. **Text:** plan 0.1, 0.3, 8.5, 8.6 row S0; spec FR-053.

1. Look, and run no build and no test:
   - the roadmap says that Phases 25, 22, 23 and 19 are built or complete, and each has a `compliance.md`;
   - `P19/lane-common.mjs`, `TH/presentation_test_session.h`, `TH/parameter_list.h`, `src/validator/condition-values.ts` and the job `native-plugins-windows` exist;
   - `build/krate-demo-probes/CMakeCache.txt`, when it is there, has `KRATE_PRESENTATION_API` ON and both install switches OFF. A missing tree is no stop: the workflow configures it.
2. **One phase missing: return `blocked`** (a planned stop), name it, write no file.
3. `base-check.md`, one table per phase (25, 22, 23, 19): `| What this phase relies on | FR or plan section | What the phase changed | Where it is now (file and name) | Contradiction |`. At least: `firstRunningBefore`, `liveHoldPoints`, P22's "wait until the narration ends"; the demo file's schema versions and action list;
   `rules.ts`, `tables.ts`, `limits.ts`; `ShownWhile`, `conditionValues`, `sampleConditions`, `visibleIn`; `PendingWork` and its kinds; `rebindRows`; the hooks `satisfyCondition`, `pageSwitches`, `isHiddenAndNotAutomatable`; `pumpUntil`; the host's version and `host.ready`; P19's start preset and `flush`; `segment.ts` `#issue`,
   `#settle`, `#finishTake`; `demo-ci.yml`; the lint baseline. Read what is in the tree, not what those plans say. Later tasks read this file first.
   - One line for **Iterum's base version** (`git ls-remote --tags origin "iterum/*"` against `plugins/iterum/version.json`).
   - A finding that contradicts an FR: return `blocked` with the question.
4. `exceptions.md`: `| ID | Plugin | What differs | Where it showed | Resolution | Files | Evidence | Status |`, one row for X1 to X9 of the spec. Resolution is `data`, `contract`, `accepted` or `deferred`; Status is `open` or `resolved`. X9 is `deferred` with the reason of DS4.
5. `test-edits.md`: heading, rule 9, the empty table.
6. `.gitattributes`: a comment line and `specs/krate-demo-phase20/evidence/projects/** -text`.
7. `start.md`: the findings of step 1; exactly one line `## Phase base: <40 hex>` with `git rev-parse HEAD`; the changed and untracked files of `git status --porcelain` by name, which stay untouched; **which of A1, A2 and A3 `spec.md` holds**, with the passage of plan 0.3 for each. A missing one is no stop here: it goes into the notes, so that the main
   loop can ask the user while G2 to G7 run.

**Gate:** none.

---

## G2 — Profile, lane helpers, lane input [P]

### T010 [P] — The profile wrapper for nine plugins

**Files:** new `EV/test-profile.mjs`, `EV/test-profile.test.mjs`. **Proves:** FR-050 (seeds). **Text:** plan 3.15; model `P19/test-profile.mjs` with its test.

**Test first.** Nine seeds are written: the seven of Phase 19, Iterum and Disrumpo. For **each** of the nine: a run whose command changes one byte of that seed, and one whose command removes it, exits 1 with a last line `GATE RED settings: <plugin>`. An unchanged run gives the command's own exit code. No command, or one that cannot be started: exit 2.
The child's `APPDATA`, `LOCALAPPDATA` and `USERPROFILE` lie in the fresh folder, in any spelling of the names. The folder is deleted by its full name.

**Implement** as the model, with `ROOT = 'F:/tmp/krate-demo-phase20'`. The older wrappers stay as they are.

**Gate:** EVID.

### T011 [P] — Shared lane helpers

**Files:** new `EV/lane-common.mjs`, `EV/lane-common.test.mjs`. **Text:** plan 3.15 first row, 3.14 (`lane-data.json`); model `P19/lane-common.mjs`.

**Test first:** `phaseBase20(text)` accepts exactly one `## Phase base: <40 hex>` line and refuses none, two and a short hash. `installSwitchesOff(cacheText)` is false when either switch is ON or missing. `readHeld(file)`: no file = none held. `amendmentsIn(specText)` answers for A1, A2 and A3 separately, each on a planted text with and without
its passages: A1 needs a row `**FR-056` that names `panelSettleTimes` with 301 and 5000, and `settle_too_short`; A2 needs "stays set" (or "kept") and "not drawn" in DS10, FR-027 and the edge-case row, and no "a highlight on it ends" there; A3 needs the exclusions in FR-040 **and** SC-018, with the number twelve. `sameBuildInputs(commitA, commitB)` compares
`plugins/`, `dsp/`, `host/` and the CMake files only.

**Implement.** Re-export Phase 19's helpers; add `SCRATCH_20 = 'F:/tmp/krate-demo-phase20'`, `PLUGINS_20 = ['iterum', 'disrumpo']`, and the functions above. This is the only script that knows names of plugins.

**Gate:** EVID.

### T012 [P] — The input that the lanes play

**Files:** new `EV/make-input.mjs`, `EV/make-input.test.mjs`. **Text:** plan 3.15, 7.4; spec "The input of the lanes".

**Test first:** 12 s, two channels, 48000 Hz, 32-bit float; peak -6 dBFS within 0.1 dB; a drum hit every 500 ms (a 5 ms window at each is at least 12 dB above the window 50 ms before it, chord removed by the test's own parts); a sustained chord from 0 to the end, so that no run of 50 ms is silent; two runs agree within 1e-6 per sample (no digest).

**Implement** `makeInput(): Float32Array` and `writeInput(path)`, by arithmetic from a fixed seed, with the WAV header of the application's `floatWavHeader`. The file is written below `F:/tmp/krate-demo-phase20/` only; the script refuses a path inside the repository (exit 2).

**Gate:** EVID.

---

## G3 — Shared surface (sequential)

This group writes every shared line that needs no amendment: schemas, folder lists, types, host headers, source lists and compiling placeholders with **today's behaviour**. Afterwards the headers and signatures are **frozen**. A later task may add private members to a header of its own module only.

### T020 — Contracts that no author reads, and the three lists of contract folders

**Files:** new `contracts/audio-input/{audio-input.schema.json,audio-input-contract.test.mjs}`, `contracts/audio-input/fixtures/**`, `authoring/examples/example-input.json`; `contracts/execution/{execution-log.schema.json,execution-contract.test.mjs}` with fixtures; `contracts/host-protocol/{plugin-load,process-configure,schedule-upload}.schema.json`,
`contracts/host-protocol/host-protocol-contract.test.mjs` with fixtures; `contracts/plugin-metadata/{sidecar.schema.json,plugin-metadata-contract.test.mjs}` with fixtures; `package.json`, `.github/workflows/demo-ci.yml` (step "contract tests": list and texts), `tools/hooks/guard-ci-gates.js`; `tests/unit/contract-globs.test.ts`.
**Proves:** SC-005 (these folders), FR-003, FR-010, FR-013, FR-015, FR-017 to FR-019 (shapes). **Text:** plan 3.1, 3.5, 3.6 (example record), 4.1, C6.

**Test first,** contract tests in the form of their folders; each malformed form with its keyword and pointer, and no fixture that fails for a second reason:
- **Input record:** a small and a full valid record. Refused: `schemaVersion` 2; an ID without `input.`; an empty description and one of 201 characters; a `fileName` with `/`, `\` or `:`; three channels; a short hash; 0 frames; a stretch with 0 frames; an unknown member. `example-input.json` validates, and a copy with a wrong `schemaVersion` does not. It has ID
  `input.example_loop`, 12 s, two channels, 48000 Hz, no silent stretch, invented hashes.
- **Execution log:** an action with and without `audioInput`; refused without the hash and with a path member.
- **Host protocol:** `plugin.load` with and without `type`, refused `"side"`; `process.configure` with 0, 1 and 16 `audioInputs` in request and response, refused 17, a missing path, an unknown member; `schedule.upload` with an `audioInput` entry, refused without `firstFrame`, with 0 frames, with a gain of 1.1. `host-protocol.lock.json` is byte-equal.
- **Sidecar:** `needsAudioInput`, `notOffered`, `resizesEditor` and the selector form of `shownWhile`: absent, a small and a large valid form; refused: an empty list, a repeated entry, an unknown reason, a `view_switch` without elements, an entry of `shownWhile` with `parameterId` **and** `selector` or with neither, a selector without cases. **No
  `panelSettleTimes`**: that is T102.
- `contract-globs.test.ts`: the folder `contracts/audio-input` is in the script. Red before `package.json` changes.
- Every file committed before this phase still validates.

**Implement.** All objects stay closed; new members are optional; no version changes. The list and the texts change in all three places in this step; `node tools/lint-gate-mirrors-ci.js` exits 0. Check that nothing which walks `authoring/examples/` takes the new file for a plugin's folder.

**Gate:** ORCH, TOOLING (`lint-gate-mirrors-ci.js`, YAML parse).

### T021 — The artifact kind `audio-input`

**Files:** `contracts/project/{project.schema.json,project-contract.test.mjs}` with fixtures; `src/project/{kinds,manifest,record,status}.ts` as far as needed; `tests/unit/{manifest,record,status-cli,interfaces}.test.ts` (new cases and the pinned list). **Proves:** SC-005 (project), FR-004 (kind, "a project without inputs is unchanged"). **Text:** plan 3.2, first bullet and
"The artifact is the pair of files".

**Test first:** an entry of kind `audio-input` with the key `drum_loop` validates, its path is `inputs/drum_loop.wav`; a key with `/` or a capital letter is refused; `KIND_RULES` has the kind before `validation-report`, with no input of its own; `status` of a project without inputs has the same bytes as before and says nothing about a missing input; the manifest of
such a project is byte-equal.

**Implement** the kind and the key domain `'audio-input'`. The rule input `played` is T086's. **Gate:** ORCH.

### T022 — TypeScript: types, signatures, placeholders

**Files:** `src/host/types.ts`, `src/metadata/{types,errors}.ts`, `src/capture/types.ts` (`TakeContent`), `src/engine/execution-log.ts` (member); new placeholders `src/input/{index,measure,record}.ts`, `src/validator/{input-frames,audio-input-rules}.ts`; the readers of `ShownWhile` as far as `tsc` asks; `tests/unit/{interfaces,host-api-types,engine-api-types}.test.ts`;
`EV/test-edits.md`. **Text:** plan 3.1, 3.3, 3.5, 3.8.

**Test first:** the three type tests pin the new members.

**Implement,** with the signatures of the plan word for word:
- `ScheduleItem` gains the kind `audioInput`; `ProcessConfiguration.audioInputs?`; `PluginInfo.buses.audioInputs[].type?` and `audioOutputs[].type?`. The adapter refuses the new item by an internal error until T048.
- `ActionRecord.audioInput?`; `TakeContent.soundSpans?`.
- `SilentStretch`, `InputMeasurement`, `measureInput`, `AudioInputRecord`, `InputState`, `readInputs`, a writer `writeInputRecord`; `playedFrames`; `AudioInputFacts`.
- `audio-input-rules.ts`: `PlayInput` (type, `inputId`, optional `durationMs`, `sourceStartMs`, `levelDb`, plus `path` and `atMs`), the closed union `InputProblem` with one member per rule of plan 3.3 (`plugin_has_no_audio_input` with "no kind" or "instrument", unknown, unusable with its reason, past end, silent with the stretch, overlap with both paths and the
  earliest start), and `inputProblems(plays, kind, inputs): readonly InputProblem[]`.
- `ShownWhile` becomes the union of the parameter form and the selector form; `KnownValue` and `ConditionAnswer` as plan 3.5. Present readers narrow to the parameter form and throw an internal error for a selector until T046 and T080.
- The refusal codes of plan 3.5 without `settle_time_not_a_panel`.

Placeholders throw `not implemented`; nothing calls them. No present result changes. **Gate:** ORCH.

### T023 — Host: headers, source lists, test double

**Files:** new `host/src/input_source.{h,cpp}` (placeholder); `host/src/{schedule,capacity_ledger,process_config,process_loop}.h` and their `.cpp` (signatures only); `host/CMakeLists.txt`, `host/tests/CMakeLists.txt`; new, almost empty `host/tests/{input_test,input_refusals_test}.cpp`; `host/tests/host-source-rules.test.mjs`; `host/tests/test_double_plugin.{h,cpp}`,
`host/tests/host_test_support.{h,cpp}`. **Text:** plan 3.7, 8.2.

1. `input_source.h` exactly as plan 3.7. The placeholder player writes nothing and `loadInputs` refuses everything.
2. `ScheduleEntry::Kind::AudioInput` with **an index, never a pointer**: the index into its batch's names, first frame, frames, gain. `ScheduleBatch` gains the names. `UploadContext` gains the loaded inputs and whether the main input bus is active. `ProcessConfig` gains `std::shared_ptr<const LoadedInputs>`. `CapacityLedger` gains the plays that are still
   ahead. The parser still refuses the new entry and the new parameter by name, as today.
3. CMake: `src/input_source.cpp` in `krate_demo_host_core`; `dsp/include` as a private include folder for `core/db_utils.h` (KrateDSP is not linked); version 0.5.0; the two test files.
4. `input_source.cpp` joins `AUDIO_LOOP_FILES`. **Test first:** a planted lock and a planted allocation in the player's part of a copy are both found. The loader's part allocates on the UI thread: it is written so that the rule's malloc list has no hit.
5. The double gets switches that are off by default: copy the main input to the output; keep a record of the input samples and silence flags per block; a one-channel, a two-channel and a four-channel main input; a sidechain only; a tail that is 0. The support file gets writers for WAVs in the three layouts of SC-002.

**Verify:** capped build of host and tests, 0 warnings; `krate_demo_host_tests` green and with as many cases as before. **Gate:** NATIVE, ORCH (`host/tests/*.test.mjs`).

---

## G4 — Plugin scaffolds and parameter numbers (sequential)

**Part of both tasks.** Text: plan 3.11 to 3.13, 8.2, 9; model: the scaffold tasks of Phase 19 (`specs/krate-demo-phase19/tasks.md`, G4) and what they left in `plugins/gradus/`.

1. `plugins/<p>/CMakeLists.txt`, in `if(KRATE_PRESENTATION_API)`: `target_sources(<p>_core PRIVATE ...)` with **every** source name of the plugin's G13 tasks, `target_link_libraries(<p>_core PUBLIC krate_presentation_helper)`.
2. `plugins/<p>/tests/CMakeLists.txt`, in one such block before `krate_test_pch` and `krate_test_unity`: all test files of the plugin's G13 tasks and `parameter_numbers_test.cpp`, `tests/test_helpers/presentation_test_window.cpp`, the JSON library, the definitions of the test data folder and of the plugin's `demo` folder.
3. Compiling placeholders for all of them, each inside `#if KRATE_PRESENTATION_API`. `presentation_schema.cpp` gives the smallest table that `checkElementTable` accepts. `presentation_conformance_test.cpp` holds a comment and **no call** of the probe: the lint would report a stale baseline entry.
4. The controller, inside the option only: the service member, the interface macro, attach in `didOpen`, detach at the start of `willClose`, shutdown in `terminate`, and the accessor for tests in Seraphis's form.
5. **Test first:** `<P>_ParameterNumbers` (`[<p>][presentation]`) against the literals of plan 3.13: registered, hidden, visible and not automatable, the instances of each family; and the hidden `<P>_WriteParameterList` (`[.][parameter-list]`), which fails with one line when `KRATE_DEMO_PARAMETER_LIST` is not set. The controller is made in process with redirected settings; no
   editor opens.
6. Capped build of the test program; `<P>_ParameterNumbers` through the profile wrapper; `<P>_WriteParameterList` by name into `EV/projects/<p>/parameter-list.json`.
7. **A number that differs: return `blocked`** with the difference and the code that explains it. The main loop then corrects plan 3.13.
8. With the option OFF nothing new is compiled; `lint-presentation-api-guard.js`, `lint-plugin-editor-baseline.js` and `lint-audio-thread-allocations.js` exit 0; `lint-plugin-presentation.js` still exits 0 with the plugin on its list.

**Gate:** NATIVE for the whole group.

### T030 — Iterum

**Files:** `plugins/iterum/CMakeLists.txt`, `plugins/iterum/tests/CMakeLists.txt` (`plugin_tests` only; `approval_tests` is not touched), `plugins/iterum/src/controller/controller.{h,cpp}`; new placeholders `plugins/iterum/src/controller/{presentation_schema.h,presentation_schema.cpp,presentation_parameter_texts.h}`, `plugins/iterum/src/ui/presentation_adapter.{h,cpp}`; new
`plugins/iterum/tests/unit/presentation/{parameter_numbers,presentation_schema,presentation_views,presentation_conditions,presentation_conformance}_test.cpp`, `presentation_support.{h,cpp}` there; new `EV/projects/iterum/parameter-list.json`.

Numbers: 180 registered, 1 hidden (915), 0 visible and not automatable; families of 3, 3, 3, 16 and 16. 179 to be mapped. The controller has one active-editor pointer: the adapter gets its frame from `didOpen`, not from that pointer.

### T031 — Disrumpo, with the animation seam

**Files:** `plugins/disrumpo/CMakeLists.txt`, `plugins/disrumpo/tests/CMakeLists.txt`, `plugins/disrumpo/src/controller/controller.{h,cpp}`; new placeholders `plugins/disrumpo/src/controller/{presentation_schema.h,presentation_schema.cpp,presentation_parameter_texts.h,presentation_rows_types.h}`, `plugins/disrumpo/src/ui/presentation_adapter.{h,cpp}`; new
`plugins/disrumpo/tests/unit/presentation/{parameter_numbers,presentation_schema,presentation_views,presentation_conditions,presentation_covers,presentation_band_panels,presentation_mod_panel,presentation_conformance}_test.cpp`, `presentation_support.{h,cpp}` there; new `EV/projects/disrumpo/parameter-list.json`. **Proves also:** FR-035 (seam).

Numbers: 672 registered, 4 hidden, 72 visible and not automatable; 13 families of 4, 20 of 16, 4 of 32, 4 of 4, 7 of 2, 2 of 8, 1 of 3. The service attaches **after** the four `AnimatedExpandController`s exist. `setPanelAnimationForTest(bool)` as plan 3.12, inside the option, calls the existing `setAnimationsEnabled` on each of the four. **Test first,**
`Disrumpo_PresentationAnimationSeam` in `presentation_band_panels_test.cpp`: with the seam off, setting `Band 1 Expanded` on the controller gives the final height inside the call; with it on, the height is not final when the call returns.

---

## G5 — Independent modules, host reds, scripts, Iterum's review [P]

### T040 [P] — The decoder takes a target

**Files:** `src/narration/{decode,import}.ts`; `tests/unit/narration-decode.test.ts` (new cases only). **Proves:** SC-006 (arguments), FR-002 ("one shared place", "the voice import behaves as before"). **Text:** plan 3.1, PD3, section 6 (FFmpeg row).

**Test first:** without a target the arguments of probe and decode are byte for byte today's (literals); with 44100, 96000 and 120 s `-ar` and the output limit in bytes follow, the protocol list stays `file,pipe`, and nothing else changes; a run over the output limit is "too long".

**Implement** `DecodeTarget`, `VOICE_TARGET`, the parameters. `measureVoice` is not changed. No new FFmpeg option. **Gate:** ORCH.

### T041 [P] — Peak and silent stretches

**Files:** `src/input/measure.ts`; new `tests/unit/input-measure.test.ts`. **Proves:** SC-006 (a), FR-055. **Text:** plan 3.1 (`measure.ts`), spec FR-055.

**Test first,** on made-up samples at 44.1 and 48 kHz: a silent run of 49 ms is no stretch and one of 50 ms is (counted as `frames × 1000 ≥ 50 × sampleRate`); a run of one frame that ends on the last frame is one; one channel loud and one silent: not silent; exactly -60 dBFS is silent, the next float above is not; two stretches keep their order; no samples:
`unreadable_audio`; a NaN and an infinity: `not_finite`; nothing above -60 dBFS: `input_is_silent`; the peak of a file at full scale is ≥ 1, one just below is < 1. The samples are not changed.

**Implement** in one pass; `SILENT_AMPLITUDE` comes from the voice import's constant. **Gate:** ORCH.

### T042 [P] — The record of an input

**Files:** `src/input/record.ts`; new `tests/unit/input-record.test.ts`. **Proves:** SC-006 (a), FR-003. **Text:** plan 3.1 (`record.ts`), 4.1 first row.

**Test first,** on temporary project folders: write and read back; `lengthMs` is rounded down; another `schemaVersion` is refused before the schema is asked; `readInputs` gives name order and, for each planted defect, exactly its `problem` and no throw: WAV missing, WAV with one changed byte, record that is no JSON, record of another version, record whose ID does not fit its file name; no path of
the machine in the file; a folder without `inputs/` gives an empty list. `authoring/examples/example-input.json` is read by the same function.

**Implement** with the project's file system and atomic writers. **Gate:** ORCH.

### T043 [P] — Frames of a play, and the input rules

**Files:** `src/validator/{input-frames,audio-input-rules}.ts`; new `tests/unit/audio-input-rules.test.ts`, `tests/unit/input-frames.test.ts`. **Proves:** SC-008 (pure half), FR-006. **Text:** plan 3.3 (Frames, table of the rules), C8, PD6; correction 1.

**Test first.** Frames: 44.1, 48 and 96 kHz; the range does not depend on the start of the play; without `durationMs` the last frame is the file's end, also for a length that is no whole number of milliseconds. Rules, one case each: no kind and `instrument`; unknown with the nearest IDs, and in an empty project; unusable for each reason; one frame past the end refused, the last frame accepted;
`sourceStartMs` at the end without a duration; a play inside a stretch refused, one that reaches one frame beyond accepted, `levelDb` changes neither; two plays that overlap refused with both paths, two that touch in milliseconds accepted, also where 44.1 kHz rounds them one sample apart. One finding per cause: an unknown input gives nothing else. Order: kind,
unknown, unusable, past end, silent, overlap.

**Implement.** Pure; no rule names, no texts. **Gate:** ORCH.

### T044 [P] — Kind of a plugin, and parameters that are not offered

**Files:** `src/metadata/{views,join,drift}.ts`; new `tests/unit/metadata-kind.test.ts`, `tests/unit/metadata-not-offered.test.ts`. **Proves:** SC-011, FR-011, FR-013 (generator half). **Text:** plan 3.5.

**Test first.** `pluginKind(buses)`: a main input: `effect`; a sidechain only, and no input: `instrument`; a bus without a type: `bus_type_missing` with "build the host again". One refusal per code: `needs_input_without_input`; `not_offered_{unknown,automatable,read_only,hidden,mapped,duplicate}`. A listed parameter is not reported as "not mapped" and is in no joined list; the report's table has ID, title and reason.
Drift: a listed parameter that became automatable, was renamed or is gone is found. A sidecar without the member gives the same objects and the same `contentHash` (pin the committed ones).

**Implement** as functions that T080 calls. **Gate:** ORCH.

### T045 [P] — Refusals for selectors and resizing panels; sampling

**Files:** `src/metadata/{presentation-check,condition-sampling}.ts`; new `tests/unit/metadata-selector.test.ts`. **Proves:** SC-011 (refusals of FR-015), FR-015, FR-017 (sidecar). **Text:** plan 3.5.

**Test first:** `selector_case_missing`, `selector_case_unknown`, `selector_value_unknown`; each `condition_*` code of Phase 19 for the selector's parameter **and** for a chosen one; `not_offered_element_unknown` for an element that is missing and for one that is neither tab nor panel; `resizes_editor_not_a_panel` for a control and an unknown ID. Sampling: selector and all chosen parameters are
read once per preset, in the order of calls that Phase 19 pinned. Entries without a selector give today's result.

**Implement.** **Gate:** ORCH.

### T046 [P] — A condition with a selector, judged

**Files:** `src/validator/{condition-values,presentation-state}.ts`; `tests/unit/{condition-values,presentation-state}.test.ts` (new cases only). **Proves:** SC-011's table of the selector, FR-015. **Text:** plan 3.5 (`judgeCondition`).

**Test first,** the table: selector unknown (the answer names the selector); selector known, chosen one unknown (it names the chosen one); both known and true; both known and false; after a preset with recorded values for both, and for the selector only; after `set_parameter` on the selector, which changes the parameter that counts. `visibleIn` gives the same four answers for an element and for
one inside it. Conditions of the parameter form are unchanged.

**Implement** `judgeCondition`; `visibleIn` calls it for both forms. **Gate:** ORCH.

### T047 [P] — One comparison of snapshots

**Files:** new `tests/helpers/compare-snapshot.ts`, `tests/unit/compare-snapshot.test.ts`; `tests/host-real/metadata-*.test.ts` (all that exist; `git ls-files` names them). **Proves:** SC-033, FR-016. **Text:** plan 3.5 (Snapshot comparison); spec FR-016.

**Test first:** equal: no difference; `kind` only in the new snapshot: accepted; another `kind`, a `kind` that the new one lacks, and `kind` plus any second difference: refused with the pointer; a wrong content hash is found also when `kind` is ignored; the build facts are treated as `comparable()` treats them today.

**Implement** `snapshotDifferences`; every `metadata-*.test.ts` uses it and loses its own copy. No assertion becomes weaker: the notes give one row per file for `test-edits.md`. The host-real files are typechecked and linted here, not run. **Gate:** ORCH.

### T048 [P] — The host adapter configures inputs and uploads plays

**Files:** `src/host/{adapter,client}.ts`; `tests/unit/host-adapter.test.ts` (new cases only). **Proves:** SC-012 (requests), FR-023. **Text:** plan 3.8 first bullet, 3.7 (`gain`, long timeout).

**Test first,** with the fake process: `configure` without inputs sends today's bytes; with two it sends names and absolute paths and uses the 30 s timeout; an `audioInput` item becomes the entry of plan 4.1 with `sample = round(atMs)` as for notes and `gain = 10^(levelDb / 20)`, exactly 1 at 0 dB; `buses.audioInputs[].type` is passed on, and is absent from an older host; the response's frame
counts are compared with nothing here. The request of 16 inputs validates against `process-configure.schema.json`.

**Implement.** **Gate:** ORCH.

### T049 [P] — One audible window per play

**Files:** `src/capture/verify.ts`; `tests/unit/capture-verify.test.ts` (new cases only). **Proves:** SC-012 (sound check), FR-024. **Text:** plan 3.8 (The sound check), second bullet.

**Test first,** with made-up window levels: one audible window anywhere in a span passes; none gives `audio_invalid` with the span's label and times; sound only after the next play has started, or only outside every span: refused; two plays of which the second is silent: the second is named; a window is cut to the span; a span shorter than 50 ms is one window; no spans: today's result, byte for
byte; spans beside audible intervals of notes: both are asked.

**Implement.** **Gate:** ORCH.

### T050 [P] — Host cases: loading and playing (red)

**Files:** `host/tests/input_test.cpp`. **Proves:** SC-001 (a), (c), SC-002, FR-019, FR-020. **Text:** plan 7.1 rows 001, 002, 3.7 (Rendering, The loader).

Tags `[host][input]`, `unpaced`, samples made by the test, files in a temporary folder.
- `KrateDemoHost_InputTwoRunsNull`: all pairs of block sizes 32, 256, 4096: `nullDepthDb` ≤ -80 on every channel; the input one sample later, and no input: above -80.
- `KrateDemoHost_InputSampleAccurate`: starts and ends at the first, a middle and the last sample of a block; the output nulls to ≤ -120 dB with the expected samples; the first and last frame of a whole file arrive unfaded, also for a length that is no whole number of milliseconds; two plays that touch.
- `_InputChannels`: mono to all channels; two channels to one as `0.5 × (l + r)`; two channels into four; the silence flags: set while nothing plays, cleared in a block with samples; a sidechain always gets zeros with flags.
- `_InputFades`: `round(0.005 × rate)` samples in and out, linear; none at the file's own start or end; a play shorter than two fades multiplies both.
- `_InputWavLayouts`: the 58-byte layout with `fact`, an extensible `fmt `, an unknown chunk before `data`: the same samples from all three.

**Gate:** NATIVE (red by assertion).

### T051 [P] — Host cases: refusals, stopping, queue, allocations (red)

**Files:** `host/tests/{input_refusals_test,alloc_test,load_test,process_test}.cpp` (new cases only in the last three). **Proves:** SC-003, SC-004, FR-018, FR-020 to FR-022. **Text:** plan 7.1 rows 003, 004, 3.7 (Refusals, Who owns the samples, `process_loop.cpp`, tables).

- `_InputConfigureRefusals`: one case per reason of plan 3.7: `input_name_invalid`, `input_name_twice`, `input_path_not_absolute`, `input_missing`, `input_format`, `input_sample_rate`, `input_channels`, `input_too_long`, `input_not_finite`, `input_cut_off`, `input_too_large` (through a seam); each with `/params/audioInputs/<i>`, no block processed, the former configuration still in force; 16 accepted, 17
  refused; names and paths are judged before any file is opened.
- `_InputUploadRefusals`: `no_audio_input_bus`, `unknown_input`, `input_range`, `input_gain`, `input_overlap` within one upload and across two; whole or nothing; after a clear the range is free again.
- `_InputQueuedThenReconfigured`: configure with set A, upload, configure again, start. Without inputs, other names, a shorter file, another rate: the start is refused with reason, upload ID and entry index, 0 blocks. A set with the same name and range: it runs and plays the **new** file's samples.
- `_InputPanic`, `_InputStop` (block sizes 32 and 4096, tail 0), `_InputClearThenPanic`: the input that the double saw is the faded one, exactly 0 after 5 ms and until the end; clear alone does not end a running play; a stop without a play processes as many blocks as before; no play goes on into the next run.
- `_InputSidechainOnly`: no input bus activated. `load_test.cpp`: `_InstrumentSetupCallsUnchanged` against the literal list of the phase base; the bus `type` of main, sidechain and output in the reply.
- `alloc_test.cpp`: `KrateDemoHost_InputAllocatesNothing`: 1000 blocks with plays that touch, fade and are panicked: 0.
- `process_test.cpp`: without a play the plugin gets the zeros and flags of today.

**Gate:** NATIVE (red by assertion).

### T052 [P] — `lane-b20.mjs`: bundles and pluginval

**Files:** new `EV/lane-b20.mjs`, `EV/lane-b20.test.mjs`. **Proves (rules):** SC-024, SC-027 (bundles), FR-047. **Text:** plan 3.15, 10 (B20); model `P19/lane-b19.mjs`.

**Test first,** one planted defect per rule: an install switch ON or uncommitted build inputs: exit 2, nothing started; the presence check gives 0 for the ON or 1 for the OFF bundle; a pluginval exit code that is not 0, also a crash code; one line more in a listing of the system VST3 folders or of `ProgramData\Krate Audio`; a warning. The path given to pluginval is absolute and
inside a build tree.

**Implement** for one data file per call: capped builds of the bundle ON and OFF and of `krate_demo_host`, warnings, `tools/check-presentation-absent.js`, pluginval at strictness 5 in a redirected profile, listings before and after. Record `EV/records/lane-b20-<p>/`.

**Gate:** EVID. Deferred: `node specs/krate-demo-phase20/evidence/lane-b20.mjs <data>`.

### T053 [P] — `lane-m20.mjs`: snapshot, presets, notes only

**Files:** new `EV/lane-m20.mjs`, `EV/lane-m20.test.mjs`. **Proves (rules):** SC-022, FR-042. **Text:** plan 3.15, 10 (M20 bullets); model `P19/lane-m19.mjs`; correction 13.

**Test first,** with a scripted session: each preset is loaded before its input, plays 2 s of it and its tail, `unpaced`; the window and floor are those of the take's check; a preset without an audible window is named, and the exit code is 1 until it stands in `exceptions.md` **and** in its own description; the notes-only take: silent exactly when the sidecar's `needsAudioInput` is true, else
exit 1; a plugin without an event input gets a take without notes, and the record says so. `--snapshot` plays nothing. `--null` calls `runNull(data, seams)` of `EV/m20-null.mjs` and returns its code. The snapshot's README has SHA-256, commit and command. No private path; the wall clock is in the record.

**Implement** on Phase 19's exports. The input comes from `make-input.mjs`. Records `EV/projects/<p>/records/lane-m20/`; the snapshot goes to `tests/fixtures/demo-files/<p>/`.

**Gate:** EVID. Deferred: `node specs/krate-demo-phase20/evidence/lane-m20.mjs <data>`, later `--snapshot`.

### T054 [P] — `m20-null.mjs`: the null test of a smoke file

**Files:** new `EV/m20-null.mjs`, `EV/m20-null.test.mjs`. **Proves (rules):** SC-001 (b), (c), SC-022. **Text:** plan 10 (M20 `--null`), 7.4, C9; model `specs/krate-demo-phase5/evidence/lane-p5-profundum.mjs`.

**Test first:** exit 2 without a passing M20 record or without the smoke file; **a file that `validateDemo` refuses ends with exit 1, and no host was started**; only an issued `ValidatedDemo` reaches `compile`; entry preset first, then all items in one upload; presentation actions left out; each run in a host process of its own; the pair at -80 dB or below passes and at -79.9 fails, on every channel; a control
(input one sample later; without input) at -80 or below is red, because then the measure sees nothing; an output without an audible window is red; the record has the hashes of demo file, report, snapshot and input, written **before** the first upload; a changed hash makes the record stale.

**Implement** `runNull(dataFile, seams)`. The lane's project (`init`, `metadata`, `import-input`, the smoke file as `demo.json`) lies in `F:/tmp/krate-demo-phase20/<p>/`. Record `EV/projects/<p>/records/lane-m20-null/`.

**Gate:** EVID. Deferred: `node specs/krate-demo-phase20/evidence/lane-m20.mjs <data> --null`.

### T055 [P] — `lane-r20.mjs`: smoke recordings and judgement

**Files:** new `EV/lane-r20.mjs`, `EV/lane-r20.test.mjs`, `EV/read-animation-setting.mjs`. **Proves (rules):** SC-023. **Text:** plan 10 (R20), 3.14; spec "Reduced motion"; model `P19/lane-r19.mjs`; correction 10.

**Test first:** exit 2 without the snapshot, the smoke file, a B20 record for the bundle in use, or a passing null record for **this** smoke file and snapshot; exit 2 with the setting's name when the data file says that panels animate and animations are off (the reading replaced); the order `init`, `metadata`, `import-input`, `validate`, `run`; one error, warning or review item of `validate` is
red; every segment needs an accepted recording with sound; no voice option is passed; frames at the times of `judgeFrames`; for a moving panel the frames between issue and completion of `expand` in the execution log, and an empty set is red; `--mod-panel` uses `EV/mod-panel-take.json` in a project of its own with `videoSize` 1000 x 830; `judgement.md` starts with every answer open; `--judge` is 0
only when every line says yes.

**Implement.** `read-animation-setting.mjs` reads `SPI_GETCLIENTAREAANIMATION` with a small query on the model of `src/capture/win32-query.ts`; it has no call that writes a setting, and the test searches its text for one. The script prints first what the user has to do. Records: hashes, logs, small frames, `judgement.md`; no video, no sound.

**Gate:** EVID. Deferred: `node specs/krate-demo-phase20/evidence/lane-r20.mjs <data>`, for Disrumpo also `--mod-panel`, then `--judge`.

### T056 [P] — `lane-s20.mjs` and `lane-a20.mjs`: pictures and AddressSanitizer

**Files:** new `EV/lane-s20.mjs`, `EV/lane-s20.test.mjs`, `EV/lane-a20.mjs`, `EV/lane-a20.test.mjs`. **Proves (rules):** SC-025, SC-026. **Text:** plan 3.15, 7.1 rows 025, 026, 10; models `P19/lane-s19.mjs`, `P19/lane-a19.mjs`.

**Test first.** S20: OFF, ON, OFF in this order; two OFF renders that differ: exit 2, `NO RESULT, repeat the run`; one pixel or one image more in ON: exit 1 with its name; a changed `plugins/<p>/images/`: exit 2. A20: an install switch ON: exit 2; a sanitizer report in any log is red, also when the program exits 0; each of `REQUIRED_CASES` must have run: the presentation and lifecycle cases of
`plugin_tests`, `disrumpo_tests` and `shared_tests`, the `[host][input]` cases, `Disrumpo_PresentationCloseDuringMove` and `KrateDemoHost_InputQueuedThenReconfigured` by name.

**Implement.** A20 in `build-asan`, RelWithDebInfo, option ON, capped, sharded through `run-gate.js` and the profile. Records `EV/records/lane-s20/`, `EV/records/lane-a20/`.

**Gate:** EVID. Deferred: `node specs/krate-demo-phase20/evidence/lane-s20.mjs`, `node specs/krate-demo-phase20/evidence/lane-a20.mjs`.

### T057 [P] — `off-tree.mjs`, lane O20

**Files:** new `EV/off-tree.mjs`, `EV/off-tree.test.mjs`. **Proves (rules):** SC-021 (OFF half, same audio), SC-027 (OFF tree). **Text:** plan 3.15, 8.2, spec SC-021; model `P19/off-tree.mjs`.

**Test first,** with seams for processes: exit 2 with nothing started when an install switch is ON, the option has the wrong value in either tree, or a tracked build input is changed; one planted warning, a red gate, a missing fingerprint case, a comparison that differs, a changed reference file of `approval_tests`: each red by name.

**Implement.** `build/krate-demo-off20` is the ON command with `-DKRATE_PRESENTATION_API=OFF`. OFF tree: the whole of `plugin_tests`, `approval_tests` and `disrumpo_tests` with the per-push filter, `--scope all` with its `# gate-all-ok:` reason. Both trees: `Iterum_BlockRate_ReferenceFingerprint` and `Disrumpo_BlockRate_ReferenceFingerprint` by name, then `node tools/compare-block-rate-fingerprints.js`.
`approval_tests` runs in the ON tree too. Everything through the profile wrapper with `--share 4`. Record `EV/records/lane-o20/result.json` with the commit.

**Gate:** EVID. Deferred: `node specs/krate-demo-phase20/evidence/off-tree.mjs`.

### T058 [P] — `unchanged-outputs.mjs` and the OFF source check

**Files:** new `EV/unchanged-outputs.mjs`, `EV/unchanged-outputs.probe.ts`, `EV/unchanged-outputs.test.mjs`, `EV/source-off.test.mjs`. **Proves:** SC-009, SC-021 (diffs), FR-008, FR-046. **Text:** plan 7.1 rows 009, 021, 3.15; models of Phase 19.

**Test first.** `unchanged-outputs`: one changed byte in each of report, catalog, compiled plan, deterministic view and manifest is found; only the texts of the listed rules are replaced, an unlisted one is red. `source-off`: with the option resolved as OFF a planted line in a `.cpp`, a header and a CMake list is found; the empty-diff list of SC-021 finds a planted change in each path it names, `dsp/`
included.

**Implement.** Nine reference sets: the instruments that have a snapshot and the fixture; a missing one is named, not skipped silently. The base is a temporary export of the phase base in the scratch folder. **Gate:** EVID; `unchanged-outputs.mjs` runs once now and is green.

### T059 [P] — `check-phase20.mjs`

**Files:** new `EV/check-phase20.mjs`, `EV/check-phase20.test.mjs`. **Proves (rules):** SC-029. **Text:** spec SC-029, FR-041, FR-051, FR-052; plan 7.1 row 029; model `P19/check-phase19.mjs`.

**Test first:** one planted defect for **each sentence** of SC-029 and of the plan's row. Checks, one function each with its name in the output: `exceptions`, `sidecarReviews` (each cited file and line exists), `hints` (each item of FR-041 by catalog ID), `documents` (FR-045: PD20, guide, both `CLAUDE.md`, the edge row, the layer and the dated sidechain line of the roadmap, found by content), `amendments` (A1 to A3 through
`amendmentsIn`), `laneHashes` (per plugin a passing M20 **and** `--null` record whose demo-file and snapshot hashes are those of the committed files), `phaseE` (nine rows; "NOT MET" for SC-016 and the deliverable while the baseline is not empty and no dated ruling is named), `noVoragoCode`, `baseCheck`, `noPrivatePaths`.

**Implement** with `--only <name,...>`. Plugin IDs come from the committed data. **Gate:** EVID.

### T060 [P] — `phase20-data.test.mjs`

**Files:** new `EV/phase20-data.test.mjs`. **Proves:** FR-042, FR-044 (configurations). **Text:** plan 3.14, 3.15 last row.

For each plugin whose folder `EV/projects/<p>/` has a `run-configuration.json`; the others are skipped **by name**: 48000 Hz, 256 samples, stereo, the editor's size (940 x 608; 1000 x 600), the seed `Krate Audio/<P>/update_state.json`; `lane-data.json` has Phase 19's form with an empty `prepareParameters`; when a snapshot is there, the README's SHA-256 is the file's; working bytes equal the committed
blob. `mod-panel-take.json`, when it is there, validates in a project of 1000 x 830. One planted defect per rule in a temporary folder.

**Gate:** EVID (two skipped now).

### T061 [P] — Iterum: identifier review

**Files:** new `EV/identifier-review-iterum.md`. **Proves:** FR-031 (identifiers), FR-033; it fixes them as data. **Text:** plan 3.11, 3.13, guide §5, `contracts/presentation/common.schema.json`; form: `P19/identifier-review-gradus.md`.

The review is the **only** source of names for the plugin's table, texts, tests and sidecar. Read `editor.uidesc`, the controller's view creation and view sync, `parameter-list.json`, `MANUAL.md`. Six tables: (1) parameters with VST ID, host title, semantic ID, name, family and key, mapped or why not: 138 singles, 5 families, 41 instances, 915 not mapped; **names carry the mode**, because titles
repeat; (2) elements with type, parent, label, parameters, key (tag, name, class, enclosing place), rectangle source, template, shows by parameter, frame popup; (3) templates: the ten of the mode container, `ByParameter`; (4) conditions, the source of `shownWhile`: ten modes, digital era, timing pattern, freeze pattern type; (5) views without an element, each with its reason; (6) checks: pattern, no
double, every parent exists.

- Mode is one `control`, never a tab (DS12). `TapPatternEditor` is one region without `relatedParameters`; its text names the two families (X7). One frame popup, `preset_browser`.
- A view that cannot be told apart by tag, name, class, enclosing place or child index: **STOP AND SURFACE** (a `uidesc` change goes to the user).

**Gate:** none; the task checks its tables with a scratch script and quotes the counts.

---

## G6 — Host code [P]

The cases of T050 and T051 are the failing tests. Headers are frozen; private members may be added to the header of the own module. No task builds; the gate does.

### T070 [P] — Loader and player

**Files:** `host/src/input_source.cpp`. **Proves:** SC-001 to SC-004, FR-018, FR-019, FR-021. **Text:** plan 3.7 (The loader, Rendering), PD10.

- Loader: RIFF chunks in any order, `fmt ` as tag 3 or extensible with that subtype, unknown chunks skipped, a chunk past the file's end is `input_cut_off`. Order: size, header, channels, rate, frames against 120 s, **then** the allocation, then the samples, finiteness by `Krate::DSP::detail::isFinite`. All files or none. A failed allocation is caught and is
  `input_too_large`.
- Player: `gain × fade(k) × file[firstFrame + k]`; the third factor of `beginRelease`; `endBlock` clears the silence flags only when it wrote a sample. No allocation, no lock, no branch on a file.

**Gate:** NATIVE, ORCH (source rules).

### T071 [P] — Upload entries and overlap

**Files:** `host/src/{schedule,capacity_ledger}.cpp`. **Proves:** SC-004, FR-019. **Text:** plan 3.7 (`schedule`, `capacity_ledger`, table).

The entry `audioInput` is parsed and judged on the IPC thread, whole or nothing, with the five reasons and `/params/entries/<i>/...`. The ledger keeps the plays that are still ahead, as it does for slates; clear and panic remove them. One function judges name, range, gain and overlap, so that T072 can call it again. **Gate:** NATIVE.

### T072 [P] — The process loop plays, stops and judges the queue

**Files:** `host/src/process_loop.cpp`. **Proves:** SC-001 to SC-004, FR-019 to FR-022. **Text:** plan 3.7 (Who owns the samples, `process_loop.cpp`), PD13.

- The four steps of a block in the plan's order. `runProcess` no longer touches the input buffers. A panic and the first block of a stop call `beginRelease()`.
- `tailLeft = max(r.tailBlocks, ceil(releaseFramesLeft / blockSize))` only when a play is running at the stop.
- `RunResources` holds its own `shared_ptr` and gives it back on the UI thread after the audio thread has ended. `checkQueueLocked` judges every queued play against the set that is configured **now**; on success it writes the index, otherwise the start is refused with reason, upload ID and entry index.
- Every applied play has a log record.

**Gate:** NATIVE, ORCH (source rules).

### T073 [P] — Bus types, activation, configuration

**Files:** `host/src/{plugin_session,process_config,host_methods}.cpp`. **Proves:** SC-004, FR-010, FR-018, FR-020. **Text:** plan 3.7 (Refusals, `plugin_session.cpp`).

`busesOf` adds `type` from `BusInfo::busType`. Audio input 0 is activated when it is `kMain`; the setup calls of a plugin without a main input are unchanged. `process.configure` checks count, names and `is_absolute()` for all entries before it opens a file, loads under the busy scope of a long UI call, swaps the set under the schedule's mutex, and answers names with
frame counts. Without the parameter request and reply are as today, and no input plays, also when the one before had some.

**Gate:** NATIVE, ORCH.

---

## G7 — Wiring in the application (sequential)

### T080 — Generator, authoring view, snapshot and catalog, with their texts (one step)

**Files:** `contracts/plugin-metadata/{authoring-view,plugin-metadata}.schema.json`, `contracts/catalog/catalog.schema.json`, their tests and fixtures; `src/metadata/{sidecar,generate,snapshot,views,diff,index}.ts` as far as needed; `src/authoring/{catalog,complete}.ts`; `src/validator/{catalog,presentation-walk,semantic-host,tables}.ts` for the selector form; `authoring/{AUTHORING,FORMAT}.md`;
`tests/helpers/metadata-fixtures.ts`; `tests/unit/{metadata-kind,metadata-not-offered,metadata-selector,metadata-generate,authoring-catalog,catalog-complete,authoring-doc,format-doc,validator-conditions}.test.ts`; `EV/test-edits.md`. **Proves:** SC-005, SC-010, SC-011, FR-009, FR-011 to FR-017. **Text:** plan 3.5, 3.6, 4.1, 4.2 row S4b, PD4, PD5.

**Test first.**
- Snapshot: `kind` once, in the authoring view; `needsAudioInput`, `resizesEditor` and the selector in the authoring view; `notOffered` in the adapter view only. A reply without a bus type refuses the generation and writes no file. Without a presentation schema `resizesEditor` is left out with a line in the report.
- Catalog: `kind` and `needsAudioInput` as the snapshot has them, neither for a snapshot without `kind`; the selector and `resizesEditor: true` on elements; for an effect `audioInputs` from the project's records: `peakDbfs` with one decimal rounded up, stretches in milliseconds rounded inward, an empty one left out, no path, no file name. `complete.ts` compares the
  list with the records and reports missing, extra and different.
- The catalogs of the instruments and the fixture are byte-equal (SC-009).
- `authoring-doc.test.ts` takes the new member names from the catalog schema and finds each in `AUTHORING.md`; `format-doc.test.ts` finds the selector and the resize mark in "presentation".

**Implement in this one task.** `AUTHORING.md`: "Reading catalog.json" (`kind`, `needsAudioInput`, `audioInputs`, what a missing member means, what to do with an empty list), "Reading the elements" (selector, resize mark). `FORMAT.md`, "presentation": set the selector, then the parameter that it chooses; the same entry state in every segment and a fitting
`videoSize`. Invented plugin only. **No `play_input` yet:** that is T082. **Gate:** ORCH.

### T081 — The command `import-input`, and the user's guide (one step)

**Files:** new `src/cli/import-input.ts`; `src/cli/{main,help,usage}.ts`, `src/input/index.ts`; `GUIDE.md`; new `tests/unit/import-input-cli.test.ts`, `tests/narration-real/import-input-real.test.ts`; `tests/unit/{guide-doc,cli}.test.ts`; `EV/test-edits.md`. **Proves:** SC-006, SC-010 (GUIDE), FR-001, FR-002, FR-009, FR-055. **Text:** plan 3.1 (command, refusals), C7, spec SC-006.

**Test first,** with the replaced process function: one case for **each** row of plan 3.1's table, with a listing and hashes of the project folder before and after (byte-identical); `--replace` keeps the ID and needs a description; the 17th input refused, `--replace` with 16 accepted; a project without a run configuration takes 48000 Hz; the lock is looked at before and after the
conversion; the full-scale warning at 0 dBFS and none just below, stored in both; the stored samples equal the decoded ones, also for a file at -40 dBFS peak; the manifest has the artifact; no path in the record. `guide-doc.test.ts`: the step stands before the export of the pack.
`import-input-real.test.ts`, opt-in: 44.1 kHz mono WAV, 48 kHz stereo WAV and FLAC, made by the test, have the right rate and length within 1 ms; a cut-off file is refused; without FFmpeg the cases fail.

**Implement** on `import-voice.ts`'s pattern. `GUIDE.md`: the step, and what a good input is. Run `npm run test:narration` once and quote the last lines. **Gate:** ORCH.

### T082 — The action `play_input`: schema, rules and texts (one step)

**Files:** `contracts/demo-file/{demo-file.schema.json,demo-file-contract.test.mjs}` with fixtures; the action type in `contracts/catalog/catalog.schema.json`; `src/validator/{types,limits,rules,tables,timeline,quality,semantic,semantic-host,gate}.ts` as far as needed; `src/engine/compile.ts` (the refusal); `src/authoring/catalog.ts` (the action row); `authoring/{FORMAT,AUTHORING}.md`;
`tests/fixtures/demo-files/rules/**`; new `tests/unit/timeline-input.test.ts`; `tests/unit/{validator-quality,validator-registry,validator-tables,validator-rules,rules-table,limits-schema,catalog-complete,authoring-catalog,format-doc,authoring-doc,report-text,interfaces}.test.ts`; `EV/test-edits.md`. **Proves:** SC-005, SC-008, SC-010, FR-005 to FR-009.
**Text:** plan 3.3, 4.1 (`play_input`), 4.2 row S5a, 7.1 "Cases of `timeline-input.test.ts`".

**Test first.**
- The six input rules, each with an accepting and a refusing fixture; the refusing one yields **exactly** its finding, with allowed values and hint of plan 3.3.
- `timeline-input.test.ts` with every case of the plan's list: `segment_not_ended` for four kinds of tail with and without `durationMs`; `duration_out_of_limits` at 99, 100, 120000, 120001; the `schema_violation`s; a play across a `load_preset`, and one that starts 299 ms after it.
- `change_not_heard` and `feature_not_demonstrated`: an input, a note, neither; for a plugin that needs an input and one that does not. A repeat member and a path as `inputId` are `schema_violation`s. A segment with 16 different inputs is valid.
- `format-doc.test.ts`: the section "play_input" with a complete valid example, the field reference, the rule and limits tables equal to schema and registry.

**Implement in this one task.** `ACTION_KINDS`, `TIMING_CLASS` (`fixed`), `ValidationContext.audioInputs`, `ResolvedSegment.plays`. `semantic.ts` turns `InputProblem` into findings (correction 1). The catalog offers `play_input` for an effect only. `validate` reads the project's inputs through `readInputs`. Until T087 `compile` refuses a file with a play by an
internal error. `FORMAT.md`: "sound" for "note" where a rule changed. `AUTHORING.md`: planning an effect (all points of FR-009). Then `npm run pin:reports`.

**Verify:** every committed example and fixture validates as before; `node specs/krate-demo-phase20/evidence/unchanged-outputs.mjs` is green with the listed texts. **Gate:** ORCH.

### T083 — The pack of an effect

**Files:** `src/authoring/{examples,build-pack,export}.ts`, `src/cli/export-pack.ts`; `tests/unit/{authoring-examples,authoring-pack,export-pack-cli,authoring-pack-refusals}.test.ts` (new cases); `tests/helpers/authoring-fixtures.ts`; `EV/test-edits.md`. **Proves:** SC-010, SC-011 (export), FR-014, FR-043. **Text:** plan 3.6 last three bullets.

**Test first,** on an invented effect: its examples are validated with the facts of `example-input.json`, read through `src/input/record.ts`; that file with a wrong `schemaVersion` is refused by its reader; its content is not in the pack; the pack's text says that the ID is invented. A project without inputs: an empty list, a warning with the import command, exit 0; with
one: no warning. An instrument's pack is byte-equal and needs no new example.

**Implement.** **Gate:** ORCH.

### T084 — Panels that resize the editor: the rule and its text (one step)

**Files:** `src/validator/{presentation-walk,semantic-host,rules,tables}.ts`; `authoring/FORMAT.md` (rule table, hint); `tests/fixtures/demo-files/rules/panel_resizes_editor/**`; new `tests/unit/presentation-resize.test.ts`; `tests/unit/{format-doc,rules-table,validator-registry,report-text}.test.ts`; `EV/test-edits.md`. **Proves:** SC-008, FR-017. **Text:** plan 3.5
(`panel_resizes_editor`), spec FR-017.

**Test first:** refused for `expand`, `collapse`, `open`, `close` and `reset_presentation_state` when each would move the panel; accepted for a reset while it is collapsed, for an `expand` of an expanded one, and for the same entry state in all segments; refused when the entry states differ, once, with both segments named. The hint names the entry state and the project's `videoSize`.

**Implement** on the states before and after each step of the walk, never on the action's name. `npm run pin:reports`. **Gate:** ORCH.

### T085 — Time added during a play, with its text (one step)

**Files:** `src/validator/timeline.ts`, `src/narration/{holds,fit}.ts` as far as needed, `src/engine/{narration-plan,apply-holds,compile}.ts` (`checkHolds`); `authoring/{FORMAT,AUTHORING}.md`; new `tests/unit/input-holds.test.ts`; `tests/unit/{engine-apply-holds,narration-hold-points,narration-holds,format-doc,authoring-doc}.test.ts`; `EV/test-edits.md`. **Proves:** SC-034, FR-054.
**Text:** plan 3.4, PD7, K8.

**Test first,** the table of SC-034, no host: a wait and a marker inside a play are offered when the file has audio left; not with none left, not in a play without `durationMs`, not in a play's tail; two points in one play never get more than what is left; a time that does not fit goes **whole** to other points, never in part; frozen-picture time uses the same budgets; P22's wait for the
narration inside a play, fitting and not fitting (the finding that P22 has). After the hold the play is longer by exactly that time, has the same start and first frame, later items have moved by the same time, no overlap, no range outside the file. `checkHolds` refuses a stored plan that breaks a budget. `validate`'s `holdable` agrees with the points in every row.

**Implement** `HoldBudget` and `HoldPoint.budget?`; one function owns budgets, and validator, `voice validate`, `compile` and the marker list call it. Files without a play give today's results. `FORMAT.md`: where time may be added; `AUTHORING.md`: leave audio in the file after a play. **Gate:** ORCH.

### T086 — The verdict is bound to the inputs that were judged

**Files:** `src/validator/gate.ts`, `src/project/{kinds,record,staleness,status}.ts`, `src/cli/validate.ts`; new `tests/unit/input-binding.test.ts`, `tests/unit/input-staleness.test.ts`; `tests/unit/{validate-cli,staleness,interfaces}.test.ts` (new cases); `EV/test-edits.md`. **Proves:** SC-007, FR-004, FR-025 (binding). **Text:** plan 3.2 (`played`, "The verdict is bound"), PD14.

**Test first.** `ValidatedDemo.audioInputs` has the ID and hash of every played input by name order, `[]` without a play. `recordValidation` answers `audio_input_changed` when the manifest has another hash. A replaced played input makes the validation report stale, an unplayed one does not; a replay artifact is not recorded under a stale report; with two inputs and two segments exactly the segment that plays the
replaced one is stale, in `status` and in the plan of `run --resume`. A report with `unknown_audio_input` is written, gates nothing, and becomes stale when the input is imported. **Nothing played: the manifest is byte-equal.**

**Implement** the rule input `{ type: 'played', kind: 'audio-input' }` as the last input of the three replay kinds (the segment's plays) and of the report (all). **Gate:** ORCH.

### T087 — The compiler places the plays

**Files:** `src/engine/{compile,pieces}.ts`; new `tests/unit/engine-input.test.ts`; `tests/unit/{compile,engine-pieces}.test.ts` (new cases). **Proves:** SC-008 (16 inputs), SC-012, SC-034 (upload), FR-023. **Text:** plan 3.8 (`compile.ts`), 3.3 (Frames), 3.4 (Applying).

**Test first:** a play in the first piece, after a must-complete action, after a hold; the item moves by the piece's base time like a note, and `earliestMs` counts it; a play is one entry even when it reaches into later pieces; without `durationMs` the frames go to the file's end; with added time the range is longer; two plays that round onto each other at 44.1 kHz: the first
loses one frame, at 48 and 96 kHz nothing; the inputs of a segment by name order, 16 of them validate as `process.configure`; every compiled range lies inside its file. A file without a play compiles byte-equal.

**Implement;** the refusal of T082 goes. **Gate:** ORCH.

### T088 — The engine configures, checks, logs and listens

**Files:** `src/engine/{segment,run,execution-log,errors,categories,pieces}.ts` as far as needed (of `pieces.ts` only `audibleIntervals`), `src/cli/run.ts`; `tests/helpers/{fake-host,fake-engine-host,engine-run-context}.ts`; `tests/unit/{engine-input,engine-run-failures,engine-cleanup,engine-segment-holds,engine-log-view,run-cli-run}.test.ts`; `EV/test-edits.md`. **Proves:** SC-007, SC-012, SC-034,
FR-004, FR-022 to FR-025. **Text:** plan 3.8, 3.2 (`run` compares), 5.

**Test first,** scripted host and fake clock:
- only the inputs of the segment are configured, no member without one; the log's `audioInput` with ID, hash, start sample, range as played and level, also after a hold; the deterministic view keeps it relative to the segment;
- `input_not_current` for a changed, a missing and a re-imported input (a `takeLock` that replaces WAV **and** record), and between two attempts; no host was started, the exit code and the text name the input and the command;
- spans: from the start to the end plus tail (finite, 0 ms for a tail of 0, `releaseAllowanceMs` for an infinite or unknown one), cut at the next play and the segment's end; a label like `play_input at /segments/0/actions/3 (input.drum_loop)`;
- with `needsAudioInput` a notes-only take asks for no sound; without it notes work as today, also beside a play;
- an abort during a play sends `schedule.clear`, then `transport.panic`; nothing of that play is in the next segment's upload. A crash and a hang during a play: the retry configures the inputs and starts the play anew.

**Implement.** `src/engine/cleanup.ts` does not change. Runs without a play give the calls, log and cleanup of the base. **Verify:** `unchanged-outputs.mjs` green. **Gate:** ORCH.

---

## G8 — Stop: the user's answers (sequential)

### T090 — Look for A1, A2 and A3 in the spec

**Files:** new or rewritten `EV/records/stop-amendments.md`. **A planned stop.** The task reads and starts nothing. **Text:** plan 0.3.

1. Run `amendmentsIn` of `lane-common.mjs` on `spec.md`, and read the named passages. The tool finds words; the task judges whether they say what plan 0.3 asks.
2. **A2 missing: `blocked`.** The helper is not touched before the answer.
3. **A1 or A3 missing: `blocked`**, unless `EV/held.md` names `disrumpo` with the missing amendment. Then T102, T113, T145 to T153, T161, T162, T171, T192, T193 and T211 return done with "held back", and the rest goes on.
4. **An answer other than the plan's assumption** (A1 "no", A2 "ends", A3 "no"): `blocked`. The plan has to be revised first (plan 0.3, last two bullets), and with it T102, T110 and T120, or T113 and T151.
5. All there: write the file with the three passages quoted, and the date of each answer.

The notes give the three questions in the plan's words (section 13, questions 2 to 4), so that the main loop can put them to the user at once.

**Gate:** none.

---

## G9 — Surface of helper and probe; settle times (sequential)

### T100 — Helper: headers, made-up editor, source list

**Files:** `H/presentation_editor_adapter.h`, `H/presentation_editor.{h,cpp}`, `H/presentation_provider.h`; `ST/CMakeLists.txt`, `ST/presentation_helper_editor.{h,cpp}`; new, almost empty `ST/test_presentation_helper_timed_panels.cpp`; `EV/test-edits.md`. **Proves:** FR-030 (unchanged). **Text:** plan 3.9, 7.1 last paragraphs, 8.2.

1. `presentation_editor_adapter.h`: `panelCanMove`, `panelMovesOverTime`, `editorHeightWith` with the default bodies of the plan.
2. `presentation_editor.h`: `PanelMove` gains `Moving` and `NotShown`. **`ShapeNotServed` stays in both enums for now,** with today's behaviour; T121 removes it, T120 removes `ShownPart::served`, and T122 their use in the provider, all in G11.
3. `presentation_provider.h`: `PendingWork::Kind::PanelMoved` with panel, wanted position and operation; nothing makes one yet.
4. `MadeUpEditor`, by a constructor option that older cases do not set: two panels that take 250 ms with VSTGUI's `ViewSizeAnimation`, one over a corner and one over the middle of a control; an adapter that notes the order of its calls, can refuse `panelCanMove`, and can change its flag at the start of a move; a panel button for a click; a panel that resizes the editor
   through the editor's **own** resize: `frameWindowSize`, rounded down, then the frame's new size, or a refusal (it is a `CFrame` and no `IPlugView`, so `StubPlugFrame` cannot do it).

**Verify:** capped build of `shared_tests`; its `[presentation]` cases green and as many as before. **Gate:** NATIVE.

### T101 — Probe: hooks and names

**Files:** `TH/presentation_conformance_{run,schema,interface}.h` (declarations and names only); `fixture-plugin/tests/fixture_conformance_support.{h,cpp}`; `EV/test-edits.md`. **Text:** plan 3.10.

The six hooks of plan 3.10 word for word, `SwitchRun` included. The check names `panels.pending`, `panels.between_seen`, `panels.superseded`, `panels.cancelled`, `panels.timeout`, `panels.closed`, each due only with a non-empty `timedPanels`. While its body is missing a new check reports nothing and is not listed as run, except in the fixture's "every check has a negative" case, where the
names stand as pending until T112. `audio.page_switches` keeps its present body.

**Verify:** `[presentation]` cases of the fixture, Profundum and Seraphis green, with the same lists of checks. **Gate:** NATIVE.

### T102 — Settle times from the sidecar to the engine, with their texts (one step; waits for A1)

**Files:** `contracts/plugin-metadata/{sidecar,authoring-view}.schema.json`, `contracts/catalog/catalog.schema.json`, tests and fixtures; `src/metadata/{types,errors,sidecar,presentation-check,generate}.ts`, `src/authoring/{catalog,complete}.ts`; new `src/validator/settle.ts`; `src/validator/{catalog,timeline}.ts`; `src/engine/{compile,segment}.ts`; `authoring/{FORMAT,AUTHORING}.md`; new
`tests/unit/{settle-times,metadata-settle-times,engine-settle-times}.test.ts`; `tests/unit/{format-doc,authoring-doc,interfaces}.test.ts`; `EV/test-edits.md`. **Proves:** FR-056 with its parts in SC-005, 008, 010, 011, 012. **Text:** plan C1, 3.3 (Panel settle times), 3.5, 3.6, 3.8 (Settle times), 4.2 row S6b, PD1, PD15.

First read FR-056 in `spec.md`. Not there, or Disrumpo held: return done, "held back". **Test first,** on the invented plugin with a panel of 800 ms:
- schema: 300 and 5001 refused, 301 and 5000 accepted; `settle_time_not_a_panel` for a control and an unknown ID; the catalog's element has `settleMs`; without a presentation schema the member is left out with a line in the report;
- validator: after `expand` a wait of 799 ms is `settle_too_short` with the number 800, 800 is accepted; the same for `collapse`, `open` and `close` on the panel; a reset takes the longest time of the panels that it moves; an action that moves nothing keeps 300; the hold points follow the same number;
- engine: the action completes at 600 ms, is a failure at 801; the timeout given to the plugin is 800; `LATE_MS` is unchanged; another action fails at 301 as today;
- without the member everything is byte-equal (`unchanged-outputs.mjs`).

**Implement** `settleMsOf` and `LiveAction.settleMs?`. `LIMITS.settleMs` stays 300. Both documents: wait at least `settleMs` after moving such a panel. `npm run pin:reports`. **Gate:** ORCH.

---

## G10 — Red cases, Disrumpo's review [P]

### T110 [P] — Helper cases: partly covered elements, resizing panels (red)

**Files:** `ST/test_presentation_helper_panels.cpp`. **Proves:** SC-013, FR-027, FR-028. **Text:** plan 7.1 "Cases of SC-013" rows FR-027 and FR-028, 7.3 first bullet, 3.9 (`presentation_bindings.cpp`, `panelIsAt`), C2.

- Covered corner and covered middle: `highlight`, `show_tooltip` and `open` answer `element_not_shown`, and the panel moves. **The case that decides A2:** a highlight is set, the panel opens: nothing is drawn; the panel closes, `checkHighlight(true, element)`: it is drawn again. A tooltip goes and a menu closes. One whole rectangle left: shown with that smaller one, as today.
- The present cases that expect `panel_shape_not_served` change to `element_not_shown` with the panel moving. **These are the only assertions of the phase that change;** the row for `test-edits.md` is in the notes. The `panel_not_moved` cases stay.
- A resizing panel at 100 and 200 %: after each move a highlight outside and one inside lie on the rectangles of their views, all rectangles are read again; at 125 % the move completes (829.6 for 830); an editor that refuses the size: `panel_not_moved`; the width is not compared.

**Gate:** NATIVE (red by assertion).

### T111 [P] — Helper cases: timed panels (red)

**Files:** `ST/test_presentation_helper_timed_panels.cpp`. **Proves:** SC-013, FR-026. **Text:** plan 7.1 "Cases of SC-013" (all rows of FR-026 and "3.9, the other rows"), 3.9 (table of the provider); spec FR-026.

Tags `[shared][presentation][helper]`. One case per row of the plan's list, names `Shared_PresentationHelper_TimedPanel_<What>`: completion in both directions, also when the adapter's flag changes at the start; overlays gone **before** `movePanel` is called; waiting requests with the time that is left, and one whose time is over; no move needed; reversal in both directions although the
view stands at its end for one tick; a click; timeout with one later state event; closed editor; refused move with 0 calls of `movePanel`; cancel alone (without `superseded`) and with a second operation for the same arrival; the same request twice; `set_presentation_state` with three changes, also cancelled after the first; a reset with two panels; the state after opening. The panel's `expanded`
changes once, at the arrival. Views move with the message loop through `pumpUntil`; the provider's own times run on the injected clock; no duration is asserted.

**Gate:** NATIVE (red by assertion).

### T112 [P] — Fixture negatives for the new checks (red)

**Files:** `fixture-plugin/tests/fixture_conformance_negatives_{behaviour,hooks,threading}_test.cpp`, `fixture-plugin/tests/fixture_conformance_support.{h,cpp}`. **Proves:** FR-029, SC-013 (planted defects). **Text:** plan 3.10.

One negative per new name, made by the hooks of the test and not by the fixture's code, and **each gives its own finding and no other**: `completed` while the live size is between the ends; never `completed`; no size between the ends ever seen; a reversed operation that is not `cancelled` with `superseded`; a cancel that says `superseded`; a wrong end after a timeout and after closing. Page switches:
one that hosts may automate; one that the real processor saves (`kBypassId`, only `isAutomatable` made to say false); one that it uses, with state bytes that the case makes equal; two silent outputs; a missing hook with a listed visible switch. `parametersShownBy`: a view that stands for four parameters, one that stands for none, and a wrong list, which is a finding. One positive with 0 findings. The pending mark of T101 goes.

**Gate:** NATIVE (red by assertion).

### T113 [P] — Disrumpo: identifier review (waits for A3)

**Files:** new `EV/identifier-review-disrumpo.md`. **Proves:** FR-031, FR-034 to FR-038, FR-040 (as data). **Text:** plan 3.12, 3.13, C3, C4; form as T061.

The tables of T061, and: 48 singles, 51 families, 549 instances; the 71 entries of `notOffered` with reason and serving elements; the 72nd, `Spectrum Mode`, mapped. IDs and names letter the nodes: `band_1.node_a.drive`.
- Four band groups; the tabs `band_N.tabs.main` and `.shape`; the panels `band_N.detail` with `.header`, `.morph`, `.node`, `.output` and 26 `.type_<name>` regions; `modulation` with `modulation.routes` and `route_01` to `route_32`.
- `band_N` and `band_N.detail.header` are pure groups without an action. The review lists the **twelve** names that SC-018 leaves out, and the **eight** sliders below the panel's edge, as two tables that the test copies (C4).
- How the panels and strips are told apart: by the hidden displays that carry the containers' tags; type controls by their enclosing switch container.
- The conditions: bands 2 to 4 by Band Count; 104 type regions by the selector. The short list with its reasons: hidden sliders, the Shape tab's single controls, the node selector there.
- The element rows of the type regions are given once as a pattern with its four bands, and are counted. The total is quoted against 4096.

A view that cannot be told apart: **STOP AND SURFACE.** **Gate:** none; counts checked with a scratch script and quoted.

---

## G11 — Helper, probe and guide [P]

The cases of G10 are the failing tests. Headers are frozen, but for the removals that T100 names. No task builds; the gate does.

### T120 [P] — Partly covered elements

**Files:** `H/presentation_bindings.{h,cpp}`. **Proves:** SC-013, FR-027. **Text:** plan 3.9 (`shownPart`), PD2.

When the open panels leave no single rectangle the answer is "nothing shown", as for a whole cover. `ShownPart::served` goes. One whole rectangle left: as today. A panel and what is inside it are never covered by it; a panel drawn later covers the earlier ones. **Gate:** NATIVE.

### T121 [P] — Moving a panel, and arriving

**Files:** `H/presentation_editor.{h,cpp}`. **Proves:** SC-013, FR-026, FR-028. **Text:** plan 3.9 (`presentation_editor`), PD9.

`movePanelTo` asks `panelCanMove` first (`NotShown`, nothing set), then `movePanel`, then `panelIsAt`: `AtPosition`, `Moving` for a panel that moves over time, else `NotMoved`. `panelIsAt` reads the live view, and compares the height of `frameDesignRect` with `editorHeightWith` within 1 design unit; never the width. `ShapeNotServed` goes from both enums. **Gate:** NATIVE.

### T122 [P] — The provider waits for a panel

**Files:** `H/presentation_provider.{h,cpp}`, `H/presentation_{operations,overlays,view_state}.{h,cpp}` as far as needed. **Proves:** SC-013, FR-026. **Text:** plan 2.2, 3.9 (table of `presentation_provider`, and the four bullets after it) in full.

Every row of the table is a case of T111. The reversal ends the first operation **before** the adapter is called. A cancel does not touch the plugin and does not say `superseded`. `expanded` in the state is the last position at which the panel stood still. A request inside or under a moving panel waits with the time that is left. After opening, a panel that is shrinking unseen is reported
collapsed and serves requests after its arrival. The wire, the codec and the lock file do not change; no timer is added; panels that do not move over time answer in the same tick as before. **Gate:** NATIVE.

### T123 [P] — The probe judges timed panels and visible page switches

**Files:** `TH/presentation_conformance_{run,sweep,operations,lifecycle,threading,schema}.h` as far as needed. **Proves:** SC-013, SC-015, FR-029. **Text:** plan 3.10, K4, K14, PD16.

The six panel checks. The first move after `setPanelAnimation(true)` in each direction is not judged; the reversal starts when a height between the ends was read; up to five moves in each direction, and none seen is a finding; `pumpUntil`, never a fixed sleep. `audio.page_switches`: a hidden switch as in Phase 19; a visible one is accepted when `isAutomatable` says false, the state bytes of
`runProcessorWith(id, 0)` and `(id, 1)` are equal, and both outputs are audible and null to ≤ -80 dB. `compareParameters` asks `parametersShownBy`. Without `timedPanels` every list of checks is as it was. **Gate:** NATIVE.

### T124 [P] — Guide, PD20 and the author's sentences

**Files:** `specs/krate-demo/contracts/{presentation-implementers-guide,presentation-api}.md`; `authoring/{FORMAT,AUTHORING}.md` (one sentence each); new `EV/guide.test.mjs`. **Proves:** FR-045 (first two bullets), FR-009. **Text:** plan 4.2 row S7, C2, PD12; spec FR-045; model `P19/guide.test.mjs`.

**Test first:** the copy of the guide's test knows the new adapter functions, hooks and check names; a name in the guide that no file has is red, and so is a new hook that the guide does not name.
**Write.** The rows "Timed panels" and "A panel that leaves no single rectangle" of §9 go; a section on timed panels, on panels that resize the editor and on partly covered elements comes. PD20: a switch that hosts can see may back a tab or a panel when it is not automatable, not saved and not used by the processor; it is set on the controller without a host edit and is then not offered as
a parameter; one that changes sound, such as a mode, never may. `panel_shape_not_served` stays in the list of reasons, marked as unused. The checklist rows that shared tests prove name them. `FORMAT.md` and `AUTHORING.md`: clear a highlight before a panel covers its control; it is not drawn while it is covered. The contract stays 1.0. **Gate:** EVID, ORCH.

---

## G12 — The shared part closed (sequential)

### T130 — The other plugins are unchanged; checks of the shared code

**Files:** new `EV/records/shared.md`; `EV/{test-edits,exceptions}.md`. **Proves:** SC-031, SC-009, SC-027 (shared), FR-030.

1. The gate of G11 is the run of SC-031: quote the `[presentation]` lines of `profundum_tests`, `seraphis_tests`, `gradus_tests`, `innexus_tests`, `membrum_tests`, `ruinae_tests`, `krate_demo_fixture_tests` and, with the API, `vorago_tests`: 0 failures. Only a program that the gate did not reach is run now. `git diff <phase base> -- plugins/*/tests/data/presentation-schema.r1.txt`
   is empty, and no assertion of those programs is changed. **A red here is a fault of the helper and is fixed there** (K6).
2. `test-edits.md` equals `git diff -U0 <phase base>` for every test file that existed at the base; rows from [P] notes are in it. `git diff --name-only <phase base>` lies in rule 1's fence.
3. The eleven lints of SC-027, `lint-plugin-presentation.js` with `--self-test`, `lint-gate-mirrors-ci.js`, `lint-test-scope.js`, `lint-tidy-scope.js`, `lint-wallclock-tags.js`: exit 0, no baseline grew.
4. `node --test "specs/krate-demo-phase20/evidence/*.test.mjs"`, `node specs/krate-demo-phase20/evidence/unchanged-outputs.mjs`.
5. clang-tidy with `-Target shared` and `-Target krate-demo`: 0 warnings. The database `build/windows-ninja` must have the option ON and hold `input_source.cpp`; when not, the notes name the configure command.
6. `shared.md`: one row per shared SC (001 (a), 002 to 013, 028, 031, 033, 034, FR-056) with the last line of its proof.

Nothing that passed on the same code is run again: a gate line counts. **Gate:** NATIVE, ORCH, TOOLING.

---

# Slices Iterum and Disrumpo

## G13 — Both effects written [P]

**Part of each task.** The identifier review binds every name, parent, key, template and condition. A name that turns out wrong is reported here and corrected in the review by the binding task of G14. Text: plan 3.11 to 3.14, 9. Models: Seraphis's files and those of Phase 19 with the same names. No [P] task builds C++, so each names in its notes what it could not check. Nothing in processor, parameters, state, presets
or resources changes. The tests are written against review and spec, not against the table.

**Tables:** constexpr row builders in the plugin's own namespace, `schemaRevision` 1, labels of 1 to 64 characters, descriptions of at most 512. **Adapters:** only what an editor click changes, set on the controller, never `performEdit`, no coordinates out, one frame per adapter (K9).

**Tests, common set:** `<P>_PresentationSchemaMatchesEditor` (SC-017, counts by type as literals from the review), `<P>_PresentationTexts`, hidden `<P>_PresentationSchemaListingWrite` (`[.][presentation-listing]`), `<P>_PresentationConditions` (SC-018, both directions, from `plugins/<p>/demo/metadata.json`). `presentation_support.{h,cpp}` has the traits of the shared session, `presetManagerForTest` on temporary folders, and
the hooks of the probe. No case calls the probe (G4, point 3).

**Sidecars:** numbers of plan 3.13, IDs of the review, `presetRoot` `../resources/presets`, `needsAudioInput: true`, `shownWhile` from the review, the hints of FR-041. Every statement comes from a source that FR-039 names. Texts are written once per family.

**Gate of the group:** ORCH and NATIVE as in "Expected reds".

### T140 [P] — Iterum: table and texts

**Files:** `plugins/iterum/src/controller/{presentation_schema.h,presentation_schema.cpp,presentation_parameter_texts.h}`. **Proves:** FR-031, FR-033.

Mode as one `control` with the parameter Mode; ten regions `mode.<name>` over ten templates, `ByParameter`; the conditional groups inside Digital, MultiTap and Freeze; `TapPatternEditor` as a region; `preset_browser` as frame popup; header and footer. No tab, no panel, no scroll container.

### T141 [P] — Iterum: adapter

**Files:** `plugins/iterum/src/ui/presentation_adapter.{h,cpp}`. **Proves:** FR-033.

The preset browser through the controller's own open and close, for the frame of this adapter. No `selectSegment`, no panel function. Mode is never set here (PD20).

### T142 [P] — Iterum: tests

**Files:** `plugins/iterum/tests/unit/presentation/{presentation_schema,presentation_views,presentation_conditions}_test.cpp`, `presentation_support.{h,cpp}` there. **Proves:** SC-017, SC-018.

The common set over all ten modes and the inner groups, split by mode when a case is over 15 s; `Iterum_PresentationPopups`: the browser opens and closes on the temporary folders with 0 edits; `Iterum_PresentationRebuildStorm` (`[lifecycle]`): 200 rounds of Mode with requests arriving and the editor closing.

### T143 [P] — Iterum: sidecar without preset texts, and project data

**Files:** new `plugins/iterum/demo/metadata.json`; new `tests/unit/metadata-iterum-sidecar.test.ts`, `tests/host-real/metadata-iterum.test.ts`; new `EV/projects/iterum/{acceptance-iterum,run-configuration,lane-data}.json`. **Proves:** SC-020, FR-012, FR-039, FR-041, FR-042.

**Test first,** on `tests/helpers/sidecar-checks.ts` with literals: 138 singles, 5 families, 41 instances, 0 pages, 101 presets, no `notOffered`, `needsAudioInput` true; the twelve manual sections with a feature and the five without, together exactly the `##` headings. `presets` stays empty here and is the one expected red. Hints: silent without an input; let it play before and during a change; the tail; set Mode first; high feedback
rings long. `metadata-iterum.test.ts` is opt-in (`KRATE_DEMO_ITERUM_VST3`, refuses a path outside a build tree) and uses `snapshotDifferences`. The run configuration as plan 3.14, 940 x 608.

### T144 [P] — Iterum: preset texts

**Files:** new `EV/projects/iterum/sidecar-presets.json`. **Proves:** FR-039.

The array `presets` for all 101 presets with a description and at least one use case, from the preset files' own values and the manual's section "Presets". Mode, and what one hears with a drum loop or a chord. T160 merges it.

### T145 [P] — Disrumpo: parameter texts

**Files:** `plugins/disrumpo/src/controller/presentation_parameter_texts.h`. **Proves:** FR-031, FR-037.

One text per single parameter and family of the review: 48 and 51. A control that shows the selected node says so.

### T146 [P] — Disrumpo: rows of the type controls

**Files:** `plugins/disrumpo/src/controller/presentation_rows_types.h`. **Proves:** FR-037.

One constexpr pattern of 26 regions and their 136 controls, made for the four bands. Each control names the parameters of all four nodes in `relatedParameters`; each region has its template and the selector's parameters as `showsByParameter`.

### T147 [P] — Disrumpo: the table put together

**Files:** `plugins/disrumpo/src/controller/{presentation_schema.h,presentation_schema.cpp}`. **Proves:** FR-034 to FR-037.

Header, spectrum, mode, sweep; the four band groups without actions, their tabs, meters, type menus, controls, and the Shape area as one region; the four detail panels with their groups; `modulation` with sources, macros, the scroll container and 32 routes. The drawing order puts the panel of the higher band on top.

### T148 [P] — Disrumpo: adapter

**Files:** `plugins/disrumpo/src/ui/presentation_adapter.{h,cpp}`. **Proves:** FR-034 to FR-036, SC-014, SC-032. **Text:** plan 3.12 (Tabs, Band detail panels, Modulation panel, Scroll container).

`selectSegment`, `movePanel` and the reads go through `Controller::setParamNormalized` and `getParamNormalized` only. `panelCanMove(N, true)` is false while the band's container is hidden, and then nothing is set. `panelMovesOverTime` for the four band panels; `panelArea` 690 x 290 at the place that `positionContainerForBand` gives. `modulation`: `editorHeightWith` 830 and 600 from the plugin's own constants. The controllers of the
animation and of the panel toggle are not changed. No function reads the Windows setting.

### T149 [P] — Disrumpo: schema, views and conditions

**Files:** `plugins/disrumpo/tests/unit/presentation/{presentation_schema,presentation_views,presentation_conditions}_test.cpp`, `presentation_support.{h,cpp}` there. **Proves:** SC-017, SC-018 (conditions).

The common set over band count, tabs, selected node and all 26 types, one case per band. `presentation_support` also has `setPanelAnimation` through the seam, `livePanelSize`, `timedPanels`, `isAutomatable`, `runProcessorWith` (1 s of input; a repeatable preset if the default sound is random, K14), `parametersShownBy` from each `Displayed` ID to its four node parameters, the nine page switches, and the host frame `StubPlugFrame`.

### T150 [P] — Disrumpo: band panels, modulation panel, scrolling

**Files:** `plugins/disrumpo/tests/unit/presentation/{presentation_band_panels,presentation_mod_panel}_test.cpp`. **Proves:** SC-014, SC-019, SC-026 (its case), SC-032. **Text:** plan 7.1 rows 014, 019, 032; spec SC-014, SC-032.

- `Disrumpo_PresentationBandPanels`, one section per panel, with **all five parts of SC-014**: start (two unjudged moves), moves (a height strictly between 0 and 290 seen while `pending`, printed; none seen fails), reversal in both directions and by a click on the button, hidden band (`element_not_shown`, `Band N Expanded` unchanged, after Band Count is raised still collapsed), reduced motion through the seam. 0 edits, equal
  state bytes.
- `Disrumpo_PresentationCloseDuringMove` (`[lifecycle]`): 200 rounds.
- `Disrumpo_PresentationModPanel`: at 100 and 200 % the sizes 1000 x 830 and 1000 x 600, a highlight on a header control and on a route on the rectangles of their views; at 125 %, and at a design width of 1100, `completed` within 1 unit of height and the width kept; 0 edits, equal state bytes. Without a plug frame: `panel_not_moved`.
- `Disrumpo_PresentationScrollTo`: the first, a middle and the last route inside the visible part after `completed`.
- `Disrumpo_PresentationAnimationSeam` of T031 stays.

### T151 [P] — Disrumpo: what the panels cover

**Files:** `plugins/disrumpo/tests/unit/presentation/presentation_covers_test.cpp`. **Proves:** SC-018 (covers), FR-040. **Text:** plan C3, C4, 7.1 row 018; spec SC-018 as amended (A3).

`Disrumpo_PresentationCovers`, Band Count 4, one case per panel N: the union over the states of SC-018, from rectangles in the live editor that no cover has cut, equals `coveredElements` in both directions. The excluded set is **derived** (touched, and without `highlight`, `show_tooltip` and `open`, or a covering panel), printed, and equals the fixed list of twelve; a thirteenth fails. The listed elements with an untouched child
are printed and equal the fixed list of eight sliders. For M higher than N nothing of panel M is covered by N. On a mismatch the case prints the union as JSON. Both fixed lists are literals of this file, copied from the review.

### T152 [P] — Disrumpo: sidecar without preset texts

**Files:** new `plugins/disrumpo/demo/metadata.json`; new `tests/unit/metadata-disrumpo-sidecar.test.ts`. **Proves:** SC-020, FR-012, FR-013, FR-015, FR-017, FR-038 to FR-041, FR-056.

**Test first,** literals: 48 singles, 51 families, 549 instances, 8 pages, 120 presets, 71 `notOffered` (9, 60, 2), `needsAudioInput` true, `resizesEditor` `["modulation"]`, `panelSettleTimes` 800 for the four panels, the six manual sections with a feature and the six without. `presets` stays empty here and is the one expected red. `coveredElements` is a first version by the review's rules; T162 corrects it from the test's output. Hints: every
item of FR-041 for both and for Disrumpo, by catalog ID. **Measure the size of the authoring view** and quote it (K1): shorter texts are the only cure, nothing is left out.

### T153 [P] — Disrumpo: preset texts and project data

**Files:** new `EV/projects/disrumpo/{sidecar-presets,acceptance-disrumpo,run-configuration,lane-data}.json`; new `tests/host-real/metadata-disrumpo.test.ts`. **Proves:** FR-039, FR-042.

As T144 for all 120 presets: bands, types, what one hears; and as T143 for the data files, 1000 x 600, `lane-data.json` says that panels animate. The test's variable is `KRATE_DEMO_DISRUMPO_VST3`.

---

## G14 — Bound and green (sequential)

**Part of each task.** The cases of G13 are the failing tests.
1. Capped build of the plugin's test program, 0 warnings. Compile errors are fixed in the plugin's presentation files. A fault of helper, probe or session is fixed **there**, with a case in `shared_tests` or a fixture negative first; then the `[presentation]` cases of the other plugins run again (SC-031). Frozen signatures stay.
2. Put `sidecar-presets.json` into the sidecar and remove the file.
3. Write `presentation_conformance_test.cpp` with `<P>_PresentationConformance` over the hooks, **and in the same step** take the plugin out of `tools/lint-plugin-presentation-baseline.json` (FR-032).
4. Compare table and review; a wrong name is corrected in review, table, texts, sidecar and tests together. Write `plugins/<p>/tests/data/presentation-schema.r1.txt` with the hidden case, read it line by line against the review, and only then let the schema case compare with it.
5. All `[<p>][presentation]` cases green through the profile wrapper and `run-gate.js`; then the ON half of SC-021: `<P>_PresetStatePaths`, `<P>_ProcessAllocatesNothing`, `<P>_EditorZoom`, the editor-lifecycle, roster and two-window cases.
6. `npx vitest run tests/unit/metadata-<p>-sidecar.test.ts`; EVID `phase20-data.test.mjs`, `source-off.test.mjs`.
7. `./tools/run-clang-tidy.ps1 -Target <p> -BuildDir build/windows-ninja -Jobs 4`: 0 warnings, and the new files are in the database.
8. `lint-plugin-presentation.js` with `--self-test`, `lint-presentation-api-guard.js`, `lint-plugin-editor-baseline.js`, `lint-plugin-state-paths.js`, `lint-audio-thread-allocations.js`, `lint-process-allocation-probe.js`, `lint-block-rate-probe.js`, `lint-option-menu-popup.js`, `lint-odr.js`: exit 0, no baseline grows.

**Files, each task:** the plugin's presentation files, tests, listing, sidecar and review; `EV/projects/<p>/*`; `tools/lint-plugin-presentation-baseline.json`; `EV/{exceptions,test-edits}.md`; and `H/`, `TH/`, `ST/` for a fault of point 1. **Gate:** NATIVE, ORCH, TOOLING.

### T160 — Iterum

All eight points. Also SC-018 for the ten modes: a forgotten condition is corrected in review and sidecar; one that `shownWhile` cannot say becomes a row in `exceptions.md`, a line in the test's short list and a hint, in this order. **Proves:** SC-015 to SC-018, SC-020, SC-021 (ON half).

### T161 — Disrumpo: bound, listed, conformant

Points 1 to 4, 6 and 8. The report of the probe must **list** the panel checks and `scroll.in_view` as run, with the animation switched on by its hook (SC-015). `presentation_conditions_`, `_covers_`, `_band_panels_` and `_mod_panel_test.cpp` may stay red until T162; they must compile. **Proves:** SC-015, SC-016, SC-017, SC-020.

### T162 — Disrumpo: panels, covers, conditions, scrolling

Points 5 and 7. SC-014, SC-018, SC-019, SC-032. `coveredElements` is corrected in one step from the JSON that the test prints; **the two fixed lists are never adjusted to the output**: a name too many or too few there stops the task. Quote the heights seen between the ends, the longest move, and each case's time; a case over 15 s is split by panel or band. A panel that needed more than 800 ms: stop (K3).

---

## G15 — Reviews, documents, lanes [P]

### T170, T171 [P] — Review of the sidecars of Iterum and Disrumpo (two tasks)

**Files:** T170 new `EV/records/sidecar-review-iterum.md`, `plugins/iterum/demo/metadata.json`; T171 the same two for `disrumpo`. **Proves:** FR-039, SC-029 (rows). One agent each, **not the one that wrote the sidecar**.

One row per parameter or family, page, preset, feature, hint and `notOffered` entry: `| ID | Statement | Source (file:line) | Finding |`. The reviewer opens every cited line. A statement without a source is corrected or removed. IDs, numbers, conditions and covers do not change here; a wrong one is reported. Afterwards the sidecar's vitest file is green, and `check-phase20.mjs --only sidecarReviews,hints` has no problem for this
plugin.

### T172 [P] — `CLAUDE.md` of both plugins, the roadmap, the checklist

**Files:** `plugins/{iterum,disrumpo}/CLAUDE.md`; `specs/Krate-demo-roadmap.md` (three places); `specs/krate-demo/contracts/presentation-api.md` (checklist rows). **Proves:** FR-045, SC-029 `documents`.

- A short presentation section each, as in `plugins/seraphis/CLAUDE.md`: files, special shapes, how the listing is written, where the sidecar is; for Disrumpo the seam and `notOffered`.
- The roadmap, each with the date: the edge row `| 20 | 5, 17, 18, 19 |`; Phase 20 from layer 9 to a new layer 10 with `[5, 17, 18, 19]`; one line that keeps the sidechain inputs of Innexus and Ruinae as a named later item whose phase the user picks.
- The checklist rows of animated panels name `Disrumpo_PresentationBandPanels` and `Disrumpo_PresentationModPanel`.

**Gate:** EVID (`guide.test.mjs`, `check-phase20.mjs --only documents`).

### T173 [P] — `lanes.md`

**Files:** new `EV/lanes.md`. **Text:** plan 10, spec "Lanes"; form of `P19/lanes.md`.

Rules shared by the lanes: who runs them, repository root, Git Bash, exit codes, one at a time and alone, nothing installs, so the user need not unload a plugin; `clean-test-output.js` does not run until the last lane has passed; no private path, no media. Then the order at both stops (T180, T200), and one entry per lane with
`| SC | Why a lane | What the user does first | First | Exact command | What it runs | Record | Pass | If it is red | Status |`:

| Lane | SC | The user first | Command from the repository root |
|---|---|---|---|
| O20 | 021 (OFF), 027 | nothing | `node specs/krate-demo-phase20/evidence/off-tree.mjs` |
| B20, per plugin | 024, 027 | nothing | `node specs/krate-demo-phase20/evidence/lane-b20.mjs specs/krate-demo-phase20/evidence/projects/<p>/lane-data.json` |
| M20, per plugin | 022 | nothing; no window, no sound device | `node specs/krate-demo-phase20/evidence/lane-m20.mjs <data>`, then `--snapshot` after a sidecar change |
| M20 `--null`, per plugin | 001 (b), (c), 022 | nothing | `node specs/krate-demo-phase20/evidence/lane-m20.mjs <data> --null` |
| R20, per plugin | 023 | **unlocks the desktop, turns notifications off, leaves mouse and keyboard alone; for Disrumpo turns the Windows setting "Animation effects" on, and back afterwards** | `node specs/krate-demo-phase20/evidence/lane-r20.mjs <data>`, for Disrumpo also `--mod-panel`; then `--judge` |
| A20 | 026 | nothing | `node specs/krate-demo-phase20/evidence/lane-a20.mjs` |
| S20 | 025 | nothing | `node specs/krate-demo-phase20/evidence/lane-s20.mjs` |
| CI | 030 | opens the roadmap's pull request | none |

After a red lane: a change under `plugins/`, `dsp/` or the host repeats B20 for what it reaches; a sidecar change repeats M20 `--snapshot`, M20 `--null` and R20 of that plugin. Not needed: an authoring trial, voice files, the CPU lane (DS14). **Gate:** EVID.

---

## G16 — First stop: OFF tree, bundles, metadata (sequential)

### T180 — Look for the results of O20, B20 and M20

**Files:** new or rewritten `EV/records/stop-a.md`. **A planned stop.** The task looks at files and starts nothing.

For each plugin that `EV/held.md` does not name: `EV/records/lane-b20-<p>/result.json` passed, for a commit with the build inputs of HEAD; `EV/projects/<p>/records/lane-m20/result.json` passed, the notes-only take included; the snapshot and its README in `tests/fixtures/demo-files/<p>/`, committed, newer than the last sidecar change, with `kind: "effect"` and `needsAudioInput: true`; every preset without an audible window named in
`exceptions.md` and in its description; `phase20-data.test.mjs` green without skipping this plugin. And once: `EV/records/lane-o20/result.json` passed. **Anything missing: `blocked`** with the exact command of `lanes.md` per point. All there: `stop-a.md` with file and hash per point, and the size of each catalog against the largest older one (K1).

**What the main loop does at this stop** (part of `lanes.md`):
1. Commit the code; `rules.ts`, `FORMAT.md` and `AUTHORING.md` in one commit. Run O20.
2. Per plugin, Iterum first: B20; M20. A silent preset goes into its description and `exceptions.md`; more than that is the user's decision, and no bar is lowered. Then the sidecar test, a commit, M20 `--snapshot`, a commit.
3. A plugin that cannot go on is written into `EV/held.md`.
4. One dated line below this paragraph, then resume with `retry_tasks: ["T180"]`, `retry_epochs: {"G16": 2}` and all earlier retry arguments.

**Gate:** none.

---

# Examples, recordings, closing

## G17 — Examples and smoke files [P]

**Part of each task.** First look: the plugin is not held, and its snapshot is committed (otherwise done, "held back"). IDs only from the committed catalog; the input is `input.example_loop`. Each file validates with 0 errors, 0 warnings and 0 review items against the facts of `authoring/examples/example-input.json`. **Proves:** SC-010 (packs), SC-020, FR-043, FR-044. **Gate:** ORCH.

**The examples task:** test first `tests/unit/authoring-examples-<p>.test.ts` (the set equals the action kinds of the catalog, `play_input` included, asked without `walkthrough.json`) and `tests/unit/authoring-pack-<p>.test.ts` (the unchanged `export-pack` into a temporary folder; catalog with `kind`, `needsAudioInput` and an empty input list; the warning; the pack's size, printed). Red: the folder does not exist, by an assertion. Then the
files `action-<type>[-<action>].json`.

**The smoke task:** test first `tests/unit/authoring-walkthrough-<p>.test.ts`, on the **compiled** file: every item of FR-044; one or two segments, 15 to 45 s in total; the input plays in every segment, from 0 of the file; one visible control changes while it plays; **the preset stands in the segment's entry** (C9); one highlight; narration texts, no voice files; no `open` of a preset browser. Then the file, and `judgeFrames` in
`EV/projects/<p>/lane-data.json`. The preset is chosen for repeatable modes: no random modulation, no noise (K2).

### T190 [P] — Iterum: examples

**Files:** new `authoring/examples/iterum/action-*.json`, `tests/unit/authoring-examples-iterum.test.ts`, `tests/unit/authoring-pack-iterum.test.ts`. A mode is set before one of its controls is used.

### T191 [P] — Iterum: smoke file

**Files:** new `authoring/examples/iterum/walkthrough.json`, `tests/unit/authoring-walkthrough-iterum.test.ts`; `EV/projects/iterum/lane-data.json`. One segment of about 25 s: a Tape or Digital preset, a feedback change, Mode with `set_parameter`, a highlight on a control of the new mode, 8 s for the echoes.

### T192 [P] — Disrumpo: examples

**Files:** new `authoring/examples/disrumpo/action-*.json`, `tests/unit/authoring-examples-disrumpo.test.ts`, `tests/unit/authoring-pack-disrumpo.test.ts`. `scroll_to` and what lies in `modulation` only with the panel in the entry state; no example moves it. After `expand` and `collapse` a wait of at least `settleMs`. `Selected Node` and the node's type are set before a type's control is named.

### T193 [P] — Disrumpo: smoke file, and the take of the modulation panel

**Files:** new `authoring/examples/disrumpo/walkthrough.json`, `tests/unit/authoring-walkthrough-disrumpo.test.ts`; new `EV/mod-panel-take.json`; `EV/projects/disrumpo/lane-data.json`. **Proves also:** FR-017 (the recipe).

Two segments of about 15 s: (1) `expand` of `band_1.detail`, a wait of at least 800 ms, a highlight on the drive of the selected node, `band_1.node_a.drive` changed, the highlight cleared, `collapse`; (2) a node's type changed with the spectrum visible. A preset with Selected Node A. `judgeFrames`: the moving panel, the open panel with its highlight, two different spectrum curves. `mod-panel-take.json`: one segment with
`modulation` expanded in the entry state, `scroll_to` route 1, a highlight on it, the input playing; the test validates it in a project of 1000 x 830.

---

## G18 — Second stop: null test and recordings (sequential)

### T200 — Look for the results of M20 `--null` and R20

**Files:** new or rewritten `EV/records/stop-b.md`. **A planned stop**, as T180.

For each plugin that is not held: `EV/projects/<p>/records/lane-m20-null/result.json` passed: every pair ≤ -80 dB and both controls above; `EV/records/lane-r20-<p>/result.json` passed; both for the committed smoke file and snapshot (hashes); every line of `judgement.md` says yes; for Disrumpo also the take of `--mod-panel`, and named frames with the moving panel. `check-phase20.mjs --only laneHashes` has no problem. **Missing: `blocked`** with
the command, and with what the user does first.

**What the main loop does:** commit the examples. Per plugin M20 `--null`. **It does not null: stop and ask the user**; the bar stays (K2). Then ask the user for the desktop and run R20: Iterum once, Disrumpo twice. Judge the frames; a "no" is a defect. Commit the records, add a dated line here, resume with `retry_tasks: ["T200"]`, `retry_epochs: {"G18": 2}` and all earlier retry arguments.

**Gate:** none.

---

## G19 — One closing task per slice [P]

**Part of each task.** One row per SC with a clause for this plugin: 001, 014 to 027, 029, 032 as far as they apply: `| SC | Proof (test, file, record) | Result line, copied | State |`. State is `met`, `open: lane <id>`, `pending-ci` or `held: <reason>`. Numbers are copied from logs and records, never from memory, and nothing that passed is run again. `check-phase20.mjs --only sidecarReviews,hints,laneHashes,noPrivatePaths` has no problem for this
plugin. A slice closes without the other (FR-052). **Gate:** EVID.

### T210 [P] — Iterum slice closed

**Files:** new `EV/records/slice-iterum.md`. With the null depths, and `approval_tests` with unchanged reference files.

### T211 [P] — Disrumpo slice closed

**Files:** new `EV/records/slice-disrumpo.md`. With the real time of the recorded `expand`, the size of the pack and what was done about it (K1), and the two fixed lists of C4.

---

## G20 — Integration (sequential, last group)

### T220 — The CI legs

**Files:** `.github/workflows/demo-ci.yml`. **Proves:** FR-050; SC-030 is PENDING-CI. **Text:** plan 8.4.

The two legs of `native-plugins-windows` and the matrix member `tests`, which the older legs get as `<plugin>_tests`. The presentation gate keeps Phase 19's filter. Iterum's leg has one more command, `run-gate.js --scope all` for `approval_tests` with the per-push exclusions and its `# gate-all-ok:` reason. The profile step seeds the leg's own plugin. `metadata-<p>.test.ts` runs with the leg's bundle by absolute path. Confirm and quote:
`native-windows` reaches the new host, shared and fixture cases; `orchestrator-windows` finds the new vitest files; the contract list is T020's; `build-windows` of `ci.yml` checks all nine bundles for absence.

**Verify:** the YAML parses; `lint-serial-test-runs.js`, `lint-test-scope.js`, `lint-tidy-scope.js`, `lint-gate-mirrors-ci.js`, each with `--self-test` where it has one, exit 0. Written, **not pushed**. **Gate:** TOOLING.

### T221 — Exceptions and the statements for compliance

**Files:** `EV/exceptions.md`; new `EV/compliance-statements.md`. **Proves:** FR-049, FR-051.

- Every row of `exceptions.md` is `resolved` with its evidence, or `deferred` with a reason; the notes of all tasks are compared with the list. X9 stays deferred, with the roadmap's line.
- `compliance-statements.md`, word for word ready for `compliance.md`: the Phase E statement with **nine rows**, one line of evidence per plugin, one contract version, one helper, one probe, one lint with the final baseline; `expand` and `collapse` proved on a panel that animates in a product plugin; what E14 leaves open; bugs of the published editors that this work found. **While the baseline is `["vorago"]`** the statement says that Phase E stays open, that
  SC-016 and the deliverable are NOT MET, and that they wait for the user's ruling on Vorago. "Delivered" for eight of nine needs that ruling with its date.

**Gate:** EVID.

### T222 — Lints, PENDING-CI, lanes, closing checks

**Files:** new `EV/records/closing.md`; `EV/{lanes,test-edits}.md`. No source change; a red is fixed by the closing gate's fixer in the file that owns it.

Run and quote the last line of each, unless the same code passed it already:
1. `node specs/krate-demo-phase20/evidence/unchanged-outputs.mjs`; `node --test "specs/krate-demo-phase20/evidence/*.test.mjs"` with `source-off.test.mjs` and 0 skipped plugins, or only a held one by name.
2. `node specs/krate-demo-phase20/evidence/check-phase20.mjs`: only `phaseE` may be red here, because the comply step writes `compliance.md`.
3. The lints `lint-serial-test-runs.js`, `lint-test-scope.js`, `lint-tidy-scope.js`, `lint-odr.js`, `lint-plugin-editor-baseline.js`, `lint-plugin-state-paths.js`, `lint-audio-thread-allocations.js`, and the rest of SC-027; `lint-plugin-presentation.js` with `--self-test` and the baseline of SC-016.
4. clang-tidy for the changed files with `-Target shared`, `iterum`, `disrumpo`, `krate-demo`: 0 warnings.
5. SC-031 once more **only** when `H/` or `TH/` changed after T130.
6. `test-edits.md` is exact; the changed files lie in rule 1's fence; `spec.md` and `plan.md` have no change by an agent.
7. `lanes.md`: every entry has its status, and a section **PENDING-CI**: SC-030, by `demo-ci.yml` jobs `native-plugins-windows` (legs `iterum`, `disrumpo`), `native-windows`, `orchestrator-windows`, and `ci.yml` job `build-windows`; with it the host-real metadata tests of the seven instruments (SC-033).
8. **Deferred lanes, not run by any agent,** each with its command: A20 and S20; again O20 and B20 when a file under `plugins/`, `dsp/` or the host changed after their records.
9. What the main loop still commits together. The scratch folders of the agents below `F:/tmp/krate-demo-phase20/` are gone, each deleted by the task that made it; the lanes' projects and both build trees are still there.

**Gate:** the closing gate, all lanes, with `lint-odr.js` and clang-tidy. Expected reds: none.

---

## Notes for the comply step

- `compliance.md` takes the statements of T221. Until the lanes have run, SC-025 and SC-026 are `pending-lane`; SC-030 is `pending-ci`. SC-001 (b) and (c), 021 (OFF half), 022, 023 and 024 are read from the lane records, for the commit and hashes they name.
- No row passes on a script's unit tests alone: the tests prove the rules, the lane's record proves the claim.
- SC-015 for Disrumpo needs the panel checks and `scroll.in_view` in the list of checks that ran; an absence of findings is not enough. SC-014 needs a height seen between the ends.
- SC-016 is NOT MET with `["vorago"]`. The user's blanket approval does not count as the yes for Vorago (spec, "Pending confirmation").
- FR-056 exists only after A1. The rows of A1 to A3 cite the date of the user's answer.
- SC-006 (b) is the opt-in run of T081; its last lines are in the notes of that task.
- The stage must not run the workflow's cleanup while a lane of this phase is open (plan 0.1).
