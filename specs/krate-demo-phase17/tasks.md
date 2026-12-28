# Tasks: Krate Demo Phase 17, Shared Presentation SDK, Conformance Suite and Documentation

**Spec:** `specs/krate-demo-phase17/spec.md` (DS1 to DS9, FR-001 to FR-060, SC-001 to SC-037).
**Plan:** `specs/krate-demo-phase17/plan.md` (section 0 start and spec corrections, 2 architecture, 3 modules, 5 error model, 7 tests, 8 build and CI,
9 plugin side, 10 lanes, 11 safety, 12 R1 to R13, 13 PD1 to PD11).
**Contract:** `specs/krate-demo/contracts/presentation-api.md` v1.0, no rule changes. **Roadmap:** `specs/Krate-demo-roadmap.md`, Phase 17.
**Date:** 2026-12-26. **Branch:** `feat/krate-demo`. HEAD at writing: `65f795865`.
**Status:** DRAFT task list. Nothing implemented. **Platform:** Windows only.

---

## How to read this file

- Groups run in order. In a group marked **[P]** the tasks run at the same time. Their file lists are pairwise disjoint. Each file is new in this
  phase: either the task creates it, or an earlier sequential task created it as a placeholder for exactly this task.
- Every edit of a shared or existing file (a `CMakeLists.txt`, `controller.{h,cpp}`, an existing test, a document, a workflow) is in a sequential group.
- Each task is the executor's binding instruction. Where it names a section of `plan.md`, a PD or an SC row, **that text binds the task as if copied
  here**, as amended by "Corrections to the plan". Every bullet of an SC row that a task proves is an assertion.
- **Canonical order: failing test → implement → zero warnings → tests pass.** This phase has no probe task, so there is no exemption.
- Short names, as in the plan: `SH` = `plugins/shared/src/presentation`, `H` = `SH/helper`, `PR` = `plugins/profundum`, `SE` = `plugins/seraphis`,
  `FX` = `apps/krate-demo/fixture-plugin`, `EV` = `specs/krate-demo-phase17/evidence`, `TH` = `tests/test_helpers`. In a command the name is always
  written out.
- "The profile" = `node specs/krate-demo-phase17/evidence/test-profile.mjs`, put in front of a test command.
- **No demo-file schema change**, so no `FORMAT.md` or example change. **No new test executable**, so no scan-root or tidy-script change (plan 8.4).
  A task that finds it needs one STOPS AND SURFACES.
- Never commit, never push, never trigger CI. The main loop commits; the user opens the one roadmap pull request.

### Preconditions the main loop meets before the build stage

1. **Phase 16 is closed first** (FR-060): lanes V16, A16 and U16 passed on the present build and are committed. Only the user can ask for an earlier start.
   Then `start.md` holds the request in the user's words.
2. Spec, plan and this file are committed. Other uncommitted files (at writing: `macos.txt` and a `demo.json` of Phase 16's trial) are listed in
   `start.md` by name and stay untouched. No two phase workflows run in this working tree at the same time.
   **Added to rule 1 on 2026-12-26 (main loop):** `FX/src/fixture_provider.h` (two private declarations for the repairs of G12),
   `apps/krate-demo/host/tests/settings_test.cpp` (the case gets a profile of its own, so shards cannot disturb it) and `tools/lint-odr.js` (`4ee029324`).
3. **Every commit of this phase has the words `phase 17` in its subject** (PD9). The scope check of T124 depends on it.
4. `apps/krate-demo/node_modules` exists.
5. The seven checks of plan 0.1 are answered in `EV/records/start.md`, by the main loop. Check 7 (the base figures) runs through `test-profile.mjs`, which
   T001 writes. So the first run of the build stage normally stops at T011. The main loop then writes the record and resumes with `args.unblock`.

### Dispatch instructions (read before converting this file into groups)

- **`native_targets`:** `krate_presentation_helper` (from G4 on), `krate_demo_host`, `KrateDemoFixture`. **Never the bundle targets `Profundum` or `Seraphis`.**
- **`test_targets`:** `profundum_tests`, `seraphis_tests`, `shared_tests`, `krate_demo_fixture_tests`, `krate_demo_host_tests`.
- **`plugins_touched`:** `profundum`, `seraphis`.
- **`args.gate_prefix`:** `node specs/krate-demo-phase17/evidence/test-profile.mjs`. Every run of a test executable goes through it. T001 creates the file
  before the first native gate.
- **`args.build_tree`:** `dir` = `build/krate-demo-probes`; `configure` =
  `"C:/Program Files/CMake/bin/cmake.exe" -S . -B build/krate-demo-probes -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DSMTG_CXX_STANDARD=20 -DVSTWORK_BUILD_TESTS=ON -DVSTWORK_BUILD_KRATE_DEMO_PROBES=ON -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF -DGIT_EXECUTABLE="C:/Program Files/Git/cmd/git.exe"`.
- **`parallel=true`:** G1, G5, G6, G11, G12, G13. **Sequential:** G2, G3, G4, G7, G8, G9, G10, G14, G15.
- **Gate per group:** G1, G2: none (`specs/` only). G3, G4, G6, G7, G8, G10, G11, G12, G13, G14: NATIVE. G5: NATIVE and TOOLING. G9: NATIVE, ORCH and
  TOOLING. G15: TOOLING, then the closing gate with all lanes.
- **No gate lane reaches files under `specs/`.** A task that writes an evidence script runs its own checks (rule 11) and quotes their last lines. T144 runs
  all of them together.
- **Planned stops** (the task returns blocked and writes nothing further): T011 (a missing answer in `start.md`, or a class name clash); T083 (a real
  identifier in a general orchestrator file); any task that needs a frozen signature changed, an assertion changed (plan 7.5), a path outside rule 1, a
  change a host can see (R5), or a ruling that neither spec nor plan holds.

### Rules every task obeys (a task that breaks one is defective)

1. **Scope fence.** Only these paths change:
   - `plugins/shared/CMakeLists.txt`, new `H/*`, `plugins/shared/tests/CMakeLists.txt`, new `plugins/shared/tests/{test_presentation_helper*,presentation_helper_editor.*}`;
   - in `PR` and `SE`: `CMakeLists.txt`, `CLAUDE.md`, `src/controller/controller.{h,cpp}` (inside the guard only), `src/controller/presentation_*`,
     `src/ui/presentation_*`, `tests/CMakeLists.txt`, `tests/unit/presentation/*`; and `SE/tests/unit/controller/custom_view_test.cpp` (T062);
   - new `TH/presentation_conformance_*.h`, `TH/presentation_frame_walker.h`;
   - `FX/src/{fixture_ids.h,fixture_provider.cpp,fixture_controller.cpp}`, `FX/resources/editor.uidesc`, `FX/resources/probe/editor.uidesc`, `FX/tests/*`;
     `apps/krate-demo/host/tests/presentation_test.cpp`; under `apps/krate-demo/tests/` the four files and the snapshot with its README that FR-056 names;
   - new `tools/lint-plugin-presentation.js` with its baseline; `tools/lint-demo-plugin-names.js`; `tools/hooks/guard-ci-gates.js`;
     `.github/workflows/{ci,demo-ci}.yml`;
   - `specs/krate-demo/contracts/{presentation-api.md,presentation-implementers-guide.md}`, `specs/krate-demo-phase17/**`, the root `CLAUDE.md`.

   **Never:** the empty-diff list of SC-026 (`apps/krate-demo/{src,host/src,authoring,contracts,patterns}/`, `SH/presentation_contract.h`, the codec, `SH/vst3/`,
   `dsp/`, and of each plugin `resources/`, `src/{processor,parameters,preset,update}/`, `src/plugin_ids.h`, `MANUAL.md`, `CHANGELOG.md`, `version.json`),
   `src/engine/`, `tests/data/`, `images/`; any other plugin; the root `CMakeLists.txt`; any existing baseline file; another phase's evidence; `.claude/`; `macos.txt`.
2. **Never the user's real setup.** Tests build processor and controller in process. A bundle is loaded from the build tree by explicit path only. Every
   product editor of a presentation case comes from `PresentationSession`, which redirects the settings folder (`TH/scoped_settings_dir.h`), seeds the
   update state and keeps the zoom in memory. No test writes to a system plug-in folder, `ProgramData` or the user's settings.
   Scratch is `F:/tmp/krate-demo-phase17/<a folder of the task's own>`; a task deletes only that folder, by its full name, never with a wildcard.
3. **Never a lane of the main loop.** No agent builds a product bundle, runs pluginval, `tools/gen-screenshots.js`, a lane script against the real trees, a
   recording, a window on the desktop, or a measurement longer than about five minutes. No agent sets `KRATE_DEMO_PRESENTATION_EDITOR`. The task writes the
   script, tests its pure rules, and returns done with the note "deferred to the main loop at close: run `<script>`".
4. **The published build does not change.** With the option OFF the text of every source file under `PR/src` and `SE/src` is the phase base's (SC-026).
5. **VSTGUI only.** No Win32 name in the helper or in product code, no `IPlatformFrame::showTooltip`, no native menu; every `COptionMenu::popup` takes a
   completion callback. No test uses `ShowWindow`, `SendInput`, `mouse_event` or `keybd_event`.
6. **Nothing about position or structure leaves the plugin:** no rectangle, coordinate, tag number, class name or address in a document, a reason, an event or
   the text of a finding.
7. **Frozen signatures.** The headers of T030, T090 and T091 are frozen, with the signatures of plan section 3. A task adds private helpers in its own file freely.
   A needed change of a frozen signature is STOP AND SURFACE.
8. **Names in the helper** (plan section 3): no function called `begin`, `end`, `find`, `start`, `stop`, `open`, `close`, `apply`, `reset`, `process`,
   `update`, `send` or `publish`. A lint hit is cured by another name, never by a mark or a baseline line.
9. **A red that is another module's defect** is named in the notes and left red. No assertion is loosened, no tolerance widened, no case hidden, skipped or
   tagged `[long]` or `[wallclock]` to pass. A further difference between the two copies gets its row in plan 3.12 before the code is written.
10. **One heavy job at a time.** Builds:
    `"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target <one test target> -- -m:2 /nr:false`,
    only in sequential tasks and gates. **A [P] task never builds C++.** Several cases run only through
    `<the profile> node tools/run-gate.js --share 4 --bin build/krate-demo-probes/bin/Release --filter '<filter>' <exe>`; one case by name:
    `<the profile> build/krate-demo-probes/bin/Release/<exe>.exe "<name>"`. No tool call over 270 s: start detached and wait in calls of at most 270 s.
11. **Evidence scripts** are Node.js, use built-ins only, run nothing on import (`import.meta.main`), read no stdin, export their pure rules and exit with 0
    (passed), 1 (a check failed) or 2 (nothing started). Each task runs `node --check <file>` and `node --test <its .test.mjs>`.
12. **Zero warnings**, and an ODR search before every new class or struct (`grep -rn "class <Name>\|struct <Name>" dsp/ plugins/ tests/ apps/krate-demo`). Every new
    test `.cpp` under `plugins/` is wrapped with `node tools/wrap-test-unity.js`.
13. **No AI, no network, no operating-system input** in any file of this phase. A test that needs the desktop, the recorder or the network does not exist here.

### Lanes (referenced by every task)

- **NATIVE:** capped build of the targets above in `build/krate-demo-probes`; `tools/check-build-warnings.js`; `run-gate.js` through the profile with
  `'~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]'` over the cases the change reaches; `lint-presentation-api-guard.js`,
  `lint-plugin-editor-baseline.js`, `lint-plugin-state-paths.js`, `lint-audio-thread-allocations.js`, `lint-option-menu-popup.js`,
  `lint-process-allocation-probe.js`, `lint-block-rate-probe.js`, `lint-odr.js`.
- **ORCH**, from `apps/krate-demo`: `npm ci`, `npm run typecheck`, `npm run lint`, `npm test`, `npm run test:contracts`, `npm run check:no-ai`,
  `npm run check:plugin-names`; and, by the task itself, the host command of plan 7.1 with `metadata-fixture.test.ts` only (it opens no editor).
- **TOOLING:** `node --check`, a tool's own tests or `--self-test`, a YAML parse, the workflow-text lints.
- **EV**, run by the task itself: rule 11's two commands.
- **Main loop only:** O17, S17, A17, B17, W17, CI. T143 registers them.

### Corrections to the plan made in this list (binding; every assertion of plan section 7 is kept)

1. **`ParameterText` has four members:** `struct ParameterText { std::int32_t parameter = -1; std::string_view semanticId, title, description; };`. Plan 3.1 leaves
   out `semanticId`, from which both plugins' schemas take `relatedParameters`. So in each `presentation_parameter_texts.h` only the local struct
   goes, replaced by `using PresentationParameterText = Krate::Plugins::Presentation::ParameterText;`. No text changes.
2. **The helper's tests are three files**, so that three tasks can write them at the same time: `test_presentation_helper.cpp` (`…TableCheck`, `…TableShapes`,
   `…HelperViewRoster`), `test_presentation_helper_bindings.cpp` (`…RectSources`, `…ViewKeys`), `test_presentation_helper_panels.cpp` (`…Panels`, `…PanelShapes`), with one
   support pair `presentation_helper_editor.{h,cpp}`. The case names of plan 7.2 stay.
3. **The probe is one public header and seven parts.** `presentation_conformance_probe.h` keeps its path, its signatures and the function the lint looks for, and it is
   the only file a caller includes. It includes `presentation_conformance_run.h` (all types of plan 3.14, `kConformanceChecks`, `checksNotRun`, the client, the
   shared run) and the parts `…_interface.h`, `…_sweep.h`, `…_highlight.h`, `…_operations.h`, `…_schema.h`, `…_lifecycle.h`, `…_threading.h`. SC-015 and SC-017 hold for all
   of them and for the walker.
4. **The negatives are one file per group**, each with one case and one exported table; `…_CoverEveryCheck` joins the tables.
5. **`line-count.mjs` counts any git ref** (`git show <ref>:<file>`), so it can be written before the first code change and gives the base figures of FR-018.
6. **`off-tree.mjs` is a main-loop lane, "O17".** The spec allows an agent to run it. It makes four builds from emptied object folders and two full suite runs, which
   is over the five-minute limit for agents. Phase 13 decided the same.
7. **The two closing gates are a main-loop lane, "S17"** (SC-005's time, SC-006's and SC-012's records). They must be measured as at the base, which the main loop also does.
8. **`EV/compliance-statements.md` is new.** `compliance.md` is written by the workflow's report stage. FR-048's statements and the reasons of SC-009 are kept word
   for word in this file, and `compliance.md` must hold them. T124 reads this file always and `compliance.md` as soon as it exists.

### Expected reds, by gate

| After | Red and expected | Anything else red |
|---|---|---|
| G3, G4 | `Profundum_PresentationQueuedAfterClose`, `Profundum_PresentationTwoEditors` | a defect |
| G5 | those two, and the six `Shared_Presentation*` cases of T040 to T042 that run helper code. `Shared_PresentationHelperViewRoster` reads the frozen headers and is green at once; its seeded negatives show that it can fail | a defect |
| G6, G7 | those two only | a defect |
| G8, G9, G10 | none | a defect |
| G11 | `KrateDemoFixture_PresentationConformance` and the six group cases `KrateDemoFixture_ConformanceNegatives_{Interface,Behaviour,Schema,Lifecycle,Threading,Hooks}`. `…_CoverEveryCheck` compares two constant sets and is green once the six tables exist | a defect |
| G12 to G15 | none | a defect |

A case is red **by an assertion**. A crash, a hang or a build error is a defect at every gate, with one exception: G3's two cases may crash on the unmoved code
(plan 7.2, SC-008); T021 orders its assertions so that this should not happen.
Within G7 and G8 the plugin does not build between the first and the last task. That is a documented compile-red; the gate runs after the group.
Outside the gates: `node tools/lint-plugin-presentation.js` exits 1 with `no-call` for `profundum` and `seraphis` from T043 until G13. The hook and CI do not call it
before T140.

### Dependency overview

```
G1  [P] T001 profile · T002 lane helpers · T003 line count
G2  T010 spec corrections → T011 start gate (planned stop: the main loop writes start.md)
G3  T020 Profundum's session → T021 two red cases on the unmoved code
G4  T030 helper scaffold → T031 shared test scaffold
G5  [P] T040..T042 helper cases (red) · T043 lint · T044 vocabulary · T045 off-tree · T046 A17 · T047 B17 · T048 W17
G6  [P] T050..T057 helper modules
G7  T060 → T061 → T062 → T063 Seraphis on the helper
G8  T070 → T071 → T072 → T073 Profundum on the helper, two editors green
G9  T080 pins (red) → T081 the fixture's section → T082 snapshot → T083 identifier rule
G10 T090 probe scaffold → T091 fixture support → T092 oracles and plugin CMake
G11 [P] T100..T106 the fixture's case, list and negatives (red)
G12 [P] T110..T117 walker and probe parts
G13 [P] T120 Seraphis · T121 Profundum · T122 guide · T123 guide check · T124 source checks
G14 T130 → T131 → T132 the 13 single calls and the old check files go
G15 T140 CI, hook → T141 contract → T142 documents → T143 lanes.md → T144 closing checks
main loop: commit, O17, S17, A17, B17, W17, CI
```

### SC → task map

| SC | Test or red case | Implemented by | Proven by |
|---|---|---|---|
| SC-001, 021 | T123 | T122, T141 | EV |
| SC-002, 004, 015, 017, 026 | T124 | T030, T061, T071, T090, rule 1 | EV |
| SC-003 | T040, T041 | T050 to T057 | NATIVE |
| SC-005 | T120, T121 | G6 to G12 | NATIVE; time: T011 and lane S17 |
| SC-006 | T132 | T062, T072, T130, T131 | NATIVE, lane S17 |
| SC-007 | existing `…SchemaRevision` cases | T060, T070 | NATIVE, T124 |
| SC-008 | T021 | T057, T073 | NATIVE |
| SC-009 | T003 | T061, T071, T073 | EV, T144 |
| SC-010 | T062, T040 | T062, T054 | NATIVE, lane O17 (OFF half) |
| SC-011, 036 | T100 | T081, T110 to T117 | NATIVE |
| SC-012 | T044 | T090 | lane S17 |
| SC-013 | T101 to T106 | T091, T110 to T117 | NATIVE |
| SC-014 | T120, T121 | T113 | NATIVE |
| SC-016 | T046 (rules) | G6 to G13 | lane A17 |
| SC-018, 019 | T043 | T043, T120, T121 | TOOLING, T140 |
| SC-020 | the lint itself | T140 | TOOLING |
| SC-022 | T123, T124 | T142 | EV |
| SC-023 | T083 | T083 | TOOLING, T083's copies |
| SC-024, 025 | T045 (rules) | rule 4 | lane O17 |
| SC-027 | the lints | every task | NATIVE, T144 |
| SC-028 | T045 (rules) | every task | lane O17 (warnings); closing gate and T144 (tidy) |
| SC-029 | T047 (rules) | G6 to G8 | lane B17 |
| SC-030 | T048 (rules) | G6 to G8 | lane W17 |
| SC-031 | none possible | T140 | PENDING-CI |
| SC-032 | T001 | T001 | EV, NATIVE |
| SC-033 | T080 | T081, T082 | NATIVE, ORCH, T081; the window case in lane W17 |
| SC-034 | T041, T124 | T052, T060, T070 | NATIVE, EV |
| SC-035 | T042 | T051, T052, T055, T057 | NATIVE |
| SC-037 | T011 | main loop | T011 |

**FR → task.** Section A: FR-001 T122; FR-002 T030, T124; FR-003 to FR-008 T030, T050 to T057; FR-009 T040, T050; FR-010 T053, T054; FR-011 T030, T055, T057; FR-057 T041,
T052; FR-058 T042, T052, T057. Section B: FR-012 T060, T061, T070, T071; FR-013 T055 to T057, T073; FR-014 T060, T070; FR-015 T062, T072, T132; FR-016 T021, T073; FR-017
T040, T062, T142; FR-018 T003. Section C: FR-019 to FR-022 T090, T130, T131; FR-023 to FR-025 T111; FR-026, FR-028, FR-029 T112; FR-027 T113; FR-030, FR-031 T114;
FR-032 T115; FR-033 T116; FR-034 to FR-036 T117; FR-037 T090, T124; FR-038 T100, T120, T121; FR-039 T091, T100 to T106; FR-056 T080 to T082; FR-059 T110. Sections D to G: FR-040 to
FR-042 T043; FR-043 T140; FR-044 T122; FR-045 T123; FR-046 T141; FR-047, FR-048 T142; FR-049 to FR-051 T083; FR-052, FR-055 T124; FR-053 T045; FR-054 T140; FR-060 T011.

---

## G1 — Run helpers [P]

### T001 [P] — `test-profile.mjs`

**Files:** new `EV/test-profile.mjs`, `EV/test-profile.test.mjs`. **Proves:** SC-032's wrapper half.

**Test first.** (1) `makeProfile` creates a new folder below its root with `APPDATA`, `LOCALAPPDATA` and `USERPROFILE` in it. `Krate Audio/Profundum/update_state.json` **and**
`Krate Audio/Seraphis/update_state.json` hold a `last_check_epoch` within 5 s of now. (2) `seedUnchanged` is true for untouched seeds. (3) Four red runs, each with a small Node child:
Profundum's file changed; Seraphis' changed; Profundum's removed; Seraphis' removed. Each makes `main` return non-zero although the child exits 0, and the last line starts with
`GATE RED settings:` and names the plugin. (4) A child that exits 0 returns 0, one that exits 3 returns 3. (5) `removeProfile` deletes only the folder it was given and refuses a path outside the root.

**Implement** Phase 13's wrapper (`specs/krate-demo-phase13/evidence/test-profile.mjs`) with the constant list `['Profundum', 'Seraphis']` and the root `F:/tmp/krate-demo-phase17`. Same
exports: `makeProfile`, `seedUnchanged`, `removeProfile`, `runWithProfile`, `main`. The seeds come from `seedUpdateState(appData, plugin, now)`
(`apps/krate-demo/probes/driver/launch-env.mjs:102`). The first run of the test, against an empty module, is quoted as red.

**Gate:** EV.

### T002 [P] — `lane-common.mjs`

**Files:** new `EV/lane-common.mjs`, `EV/lane-common.test.mjs`. **Proves:** the rules all lanes share (plan 10, 11).

**Test first,** each rule on planted text or folders: `phaseBase(text)` returns the hash of the one line `## Phase base: <40-hex>` and throws for none, two or a short hash;
`requireLaneRecord(name, head, readJson)` refuses a missing record, one that did not pass and one of another HEAD; `cacheValue` reads a `CMakeCache.txt` value and throws when it is absent;
`checkInstallsOff` refuses when `VSTWORK_COPY_TO_VST3_FOLDER` or `VSTWORK_INSTALL_PRESETS` is not `OFF` or missing; `cappedBuild` builds the command with `-m:2 /nr:false` and refuses more than the
given targets; `compareListings` names an added, a removed and a changed entry; `busyMachine` recognises a running build, clang-tidy, test executable and gate from a planted process list.

**Implement** as `specs/krate-demo-phase13/evidence/lane-common.mjs`, same exports (`runLogged`, `warningCheck`, `bundleCheck`, `listing` included), with this phase's paths. Nothing is imported from
another phase's evidence folder.

**Gate:** EV.

### T003 [P] — `line-count.mjs`

**Files:** new `EV/line-count.mjs`, `EV/line-count.test.mjs`. **Proves:** SC-009, FR-018, the "no machinery" half of FR-007 and FR-012.

**Test first,** on planted trees and planted refs: (1) FR-018's split: `presentation_parameter_texts.h` and `presentation_schema.cpp` up to the end of the element table are declarations, everything else is "the
rest"; blank and comment lines count. (2) A function body among the declarations that is not a `constexpr` function returning a row, a key or a place fails. (3) A line added inside a
`#if KRATE_PRESENTATION_API` block of `controller.cpp`, and one moved to a file with another name below `src/`, are both counted. (4) Machinery: one seeded case each of a mutex, a timer, a
queue of operations or requests, a class derived from `IPresentationProvider`, and a view class; each gives exit 1 and names file and line. (5) `--ref 65f795865` gives FR-018's table exactly:
Profundum 955 / 3,656 / 4,611, Seraphis 846 / 3,984 / 4,830. On the state before the move, machinery is reported and not fatal when `--ref` is given.

**Implement:** `node specs/krate-demo-phase17/evidence/line-count.mjs [--ref <commit>] [--base <commit>]`. It reads files with `git show <ref>:<file>` or from the tree, prints JSON and a
table for `compliance.md` (declarations, rest, total per plugin; the helper; all three beside 9,441), and marks a figure above 842, 917 or 9,441 as "needs a reason". Targets never change the exit code.

**Gate:** EV.

---

## G2 — Start (sequential)

### T010 — The spec corrections

**Files:** `specs/krate-demo-phase17/spec.md`.

Make the seven corrections of the table in plan 0.2, with the words of its column "New text": FR-009, FR-012, FR-058, SC-033, W17's row and "Order", Safety "Installing", review note 7. No other sentence
changes, no threshold moves.

**Verify:** `git diff --stat` names only `spec.md`; `git diff` shows the seven places and nothing else. **Gate:** none.

### T011 — The start gate

**Files:** new `EV/records/odr-search.md`. **Reads:** `EV/records/start.md`, written by the main loop. **Proves:** SC-037.

1. `EV/records/start.md` must exist and hold: the answer to each of the seven checks of plan 0.1, with the command or file behind it; exactly one line `## Phase base: <40-hex>` that is an ancestor of
   HEAD or HEAD; the uncommitted files by name; for plan 7.6 the ref given to the hook and `git diff --name-only <ref>`, the two runs' largest shard time, the smaller one marked; the paths of
   the kept `shard-times.tsv` and case times; the line counts of T003 at the base; and `EV/records/cases-before.txt` with the output of `--list-tests "[presentation]"` of `profundum_tests` and `seraphis_tests`.
2. **STOP AND SURFACE** (a planned stop) when the file or any of these is missing. Say which, and quote the command of plan 7.6 for the figures. The same when V16, A16 or U16 is open and the record holds no
   request of the user in the user's words. **An agent never answers a check itself and never runs the base figures.**
3. ODR search over `dsp/ plugins/ tests/ apps/krate-demo` for every type name of plan section 3, the corrections above, and `ShownPart`, `ShownResult`, `PanelMove`, `EditorLook`, `PresentationTestAccess`.
   Accepted: the names in namespaces `Profundum` and `Seraphis` whose files this phase deletes, and test-local names in the plugins' own test namespaces. Also accepted (decision of 2026-12-26, `odr-search.md`): `Krate::DemoFixture::ScopedExpectedUiThreadViolation`, and `PresentationTestAccess` in `Profundum` and `Seraphis`. Record each hit with file and line.
   Any other hit is STOP AND SURFACE.

**Gate:** none.

---

## G3 — Profundum's two reds on the unmoved code (sequential)

### T020 — Profundum's session learns a second editor

**Files:** `PR/tests/unit/presentation/presentation_session.{h,cpp}`.

As `SE/tests/unit/presentation/presentation_session.h` has it: `enum class WhichEditor { First, Second }`; `openSecondEditor()`; a `WhichEditor` argument with the default `First` for closing, zoom and the frame; an
event observer that runs while an event is delivered (`setEventObserver`); a way to take raw event documents since the last call. The signatures that the existing Profundum cases use stay as they are:
`takeEvents()` goes on returning decoded events and `eventDocuments()` raw ones. The second editor opens on a never-shown window of its own, and the destructor closes both, then compares the
settings.

**Failing test first:** T021's cases are this task's test; they do not compile without it. **Verify:** one capped build of `profundum_tests`; the whole `[presentation]` filter of `profundum_tests` stays green.

### T021 — The two cases of FR-016, seen red

**Files:** new `PR/tests/unit/presentation/presentation_two_editors_test.cpp`; `PR/tests/CMakeLists.txt` (one line in the guarded list, :170-192); new `EV/records/red-fr016.txt`.
**Proves:** FR-016, the red half of SC-008. Tags `[profundum][presentation][lifecycle]`.

- **`Profundum_PresentationQueuedAfterClose`** (FR-013 row 1). Queue two operations before one tick: `select` on a page that is not shown, then `highlight` on a control of that page. The observer closes the editor at the
  first event of the first operation and opens a new one. Then assert, in this order: (1) the record of the second operation is `cancelled` with reason `editor_closed`; (2) no terminal event of it was
  sent; (3) the new editor shows the default page and tab, read from its live views, and holds no highlight view; (4) the reported state equals the live views of the new editor.
- **`Profundum_PresentationTwoEditors`** (FR-013 row 3). Open a first and a second editor on one controller. Assert, in this order: (1) `lifecycle_status` says open; (2) the reported state equals the live views of the
  second editor, which starts on the default page and tab; (3) `select` on another page changes the second editor's views and none of the first one's; (4) the preset browser opens in the second frame. Then close the
  first: (5) the state of the second is unchanged and each of these still completes on it: `select` of a page, `select` of a tab under `page.advanced`, `highlight`, `show_tooltip`, `open` of a menu, `open` and
  `close` of the browser. Then close the second: (6) an open operation ends with `editor_closed` and the status says there is no editor. A second section opens two editors and closes the second one first; it
  asserts that nothing crashes and that the status says closed.
- **Order of the assertions:** what the unmoved code answers wrongly through its records comes first, so that the case is red by a `REQUIRE` before anything follows a view pointer of a closed editor.
- Run both by name through the profile on the unmoved product code. Copy both outputs into `red-fr016.txt` with HEAD. A crash counts as red and is recorded as such.

**Gate:** NATIVE. Expected reds: these two.

---

## G4 — The helper's frame (sequential)

### T030 — All helper headers, placeholder bodies, the target

**Files:** `plugins/shared/CMakeLists.txt` (inside `if(KRATE_PRESENTATION_API)`, :188-200); new `H/presentation_{element_table,view_state,operations,provider,service,bindings,menus,overlays,editor,test_seams}.{h,cpp}`,
`H/presentation_editor_adapter.h`. **Proves:** FR-002's target, FR-003's place; it freezes the signatures.

1. ODR search (rule 12). Then the CMake block of plan 8.1, with ten sources and the flags given there.
2. The headers hold every declaration of plan 3.1 to 3.10, amended by correction 1, in namespace `Krate::Plugins::Presentation`, each with one comment on its thread. Private helpers are not declared unless plan 3 names them.
3. **Complete in this task:** `presentation_test_seams.{h,cpp}` (Seraphis' version, `holdDrawer` → `holdPanels`), `presentation_editor_adapter.h` with its default bodies, and the plain structs.
4. **All other bodies are placeholders** that compile without a warning and return the empty answer, each with the comment `// PLACEHOLDER(T05x)`.
5. No token `KRATE_PRESENTATION_API`, no Win32 name, no plugin's name, no element identifier, no forbidden function name (rule 8).

**Verify:** configure, then one capped build of `krate_presentation_helper` without a warning; `node tools/lint-presentation-api-guard.js`, `node tools/lint-audio-thread-allocations.js`, `node tools/lint-odr.js`,
`node tools/lint-option-menu-popup.js`. A hit of the audio-thread lint: `--why <fn>`, then another name.

### T031 — The frame of the helper's tests

**Files:** `plugins/shared/tests/CMakeLists.txt` (:137-153); new `plugins/shared/tests/presentation_helper_editor.{h,cpp}`; new placeholder files `test_presentation_helper.cpp`,
`test_presentation_helper_bindings.cpp`, `test_presentation_helper_panels.cpp`.

1. CMake: the four `.cpp` files, `krate_presentation_helper` PRIVATE, and the definition `KRATE_PRESENTATION_HELPER_DIR` with the helper's source folder.
2. `presentation_helper_editor.{h,cpp}`, complete: a made-up editor of 1000 x 700 that is a `VSTGUI::CFrame` made as in `test_oscillator_type_selector.cpp:281`; functions that add a button, a strip, an option menu, a label, a named container and a
   view with a tag, a `'uicv'` name and a `'uilb'` label at a given rectangle; `MadeUpAdapter final : EditorAdapter` with tab groups by identifier, any number of panels with a position each, and a switch "this panel stays";
   a fake clock; the executable's own `struct PresentationTestAccess` with exactly what these tests need (tick a provider, `rebindRows`, a facade's bindings). Every function that builds a frame, a view or a font calls
   `Krate::TestSupport::ensureVstguiInitialized()` first (`TH/editor_lifecycle_harness.h:56-61`), so no case depends on one that ran before it.
3. The three test files hold their includes and one comment, no case.

**Verify:** one capped build of `shared_tests`; `node tools/wrap-test-unity.js --check plugins`; the present cases of `shared_tests` green. **Gate:** NATIVE. Expected reds: G3's two.

---

## G5 — The helper's cases, the new lint and the lane scripts [P]

T040 to T042 build nothing. The group's gate builds and shows their cases red against the placeholders (the view roster excepted). All cases have the tags `[presentation][helper]`.

### T040 [P] — Tables, shapes, view roster

**Files:** `plugins/shared/tests/test_presentation_helper.cpp`. **Proves:** SC-003 (first two bullets), SC-010's helper half.

- **`Shared_PresentationTableCheck`:** one bad table for each of the eleven `TableRule` values; `checkElementTable` returns exactly one problem with that row's identifier and that rule. Two `isPresetBrowser` rows, and one on a row that is no popup, give
  `UnsupportedType`. More than one panel is no problem. The made-up editor's tables give an empty answer. A `PresentationService` with a refused table: `startService()` returns, `tableProblems()` is not empty, and every operation answers
  `kNotInitialized`; `stopService()` and the destructor do nothing bad.
- **`Shared_PresentationTableShapes`:** seven tables: no top-level tab group; tabs under a tab; tabs under a panel; no panel; several panels; no popup; no preset browser. For each: the schema document passes the contract's own validator;
  tooltips come after all rows in row order; `selectedTab` is in the state exactly when a top-level group exists and names its selected tab; a label too long for " tooltip" stays the row's label; `note` is appended
  after a space and `description` replaces the parameter's text; a panel offers `expand` and `collapse`, never `open` and `close`, and what every other element offers (corrected 2026-12-26, plan 3.1).
- **`Shared_PresentationHelperViewRoster`:** reads the headers in `KRATE_PRESENTATION_HELPER_DIR`: exactly `PresentationHighlightView` and `PresentationTooltipView` derive from a VSTGUI view, and the only other VSTGUI base is
  `OptionMenuListenerAdapter`. Seeded negatives in memory: a third view class, one of the two missing, another base. Each is reported.

### T041 [P] — Rectangle sources and view keys

**Files:** `plugins/shared/tests/test_presentation_helper_bindings.cpp`. **Proves:** SC-003 (third bullet), the first half of SC-034.

- **`Shared_PresentationRectSources`:** `OwnView`, `StripSegment` (a `CSegmentButton` with 5 and an `IconSegmentButton` with 3 segments) and `UnionOfChildren` give rectangles written by hand in the test, each edge within 0.01. After the view has moved, `liveRect`
  gives the new place without a new bind. `UnionOfChildren` with one bound child of two is bound; with none it is in `unboundRows()`.
- **`Shared_PresentationViewKeys`:** each key alone (control tag, custom-view name, label, enclosing place, class test) and two combinations bind the right view of a frame that holds decoys. The enclosing place is tested by label, by container, by container child
  number and by `outsideContainer`. A key that fits none, one that fits two, and a row with an empty key are in `unboundRows()`, `isBound` is false, and an action on that row fails with `view_not_bound`. Views below `skipBelow` are never bound.

### T042 [P] — Panels

**Files:** `plugins/shared/tests/test_presentation_helper_panels.cpp`. **Proves:** SC-035, FR-058.

- **`Shared_PresentationPanels`,** a table with the panels A and B, B later and so above A. Driven through the provider with the made-up adapter and explicit ticks. Expanding A leaves B collapsed, and the other way round. For each panel on its own: its reported state,
  the availability of its content, `set_presentation_state`, capture and restore, reset. The shown part of an element of A with B collapsed and with B expanded over it, and of an element outside both. A panel that stays: the operation fails with
  `action_execution_failed`, reason `panel_not_moved`; no `action_completed` is sent and the state says the old position.
- **`Shared_PresentationPanelShapes`,** `cutAway` and the operations, against rectangles written by hand. A panel from below, above, left and right leaves the expected rectangle; one that covers all leaves an empty one; one that covers nothing leaves
  the whole. The side panel x 700-900, y 0-600 over an element x 650-750, y 100-200 leaves x 650-700, y 100-200. A corner, a strip through the middle and a hole: `highlight` fails with `panel_shape_not_served` and draws nothing; `expand` over an element that is highlighted,
  and over one whose tooltip shows, fails with the same reason, the panel does not move and the highlight stays. The reason of an element that is wholly covered is `element_not_shown`.

### T043 [P] — The ratchet lint

**Files:** new `tools/lint-plugin-presentation.js`, `tools/lint-plugin-presentation-baseline.json`. **Proves:** SC-018, FR-040 to FR-042.

**Test first, as `--self-test`** on temporary trees, each with its clean and its red side: the call present and registered; the call removed (`no-call`); the call only in a comment, and only in a string (`no-call`); a test file that no `CMakeLists.txt` registers, and
one registered only in a comment (`call-not-registered`); a listed plugin that has the call (`stale-entry`); an entry without a directory (`entry-without-directory`); an entry outside the seven (`entry-not-allowed`); a new plugin directory without a call; a list of
another shape (`bad-list`). `shared` is never asked.

**Implement** plan 3.17, first half, on the model of `tools/lint-process-allocation-probe.js` (`filesUnder`, `codeOnly`, `codeOnlyCmake`): `checkTree(root, listed)`, `--self-test`, `--root <dir>`, exit 0, 1, 2. The list is
`{ "plugins": ["disrumpo", "gradus", "innexus", "iterum", "membrum", "ruinae", "vorago"] }`. Last line on success: `lint-plugin-presentation: OK (9 plugins, 7 listed)`.

**Verify:** `--self-test` exits 0; the plain run exits 1 with exactly `no-call` for `profundum` and `seraphis` (expected until G13; note it). **Gate:** TOOLING, by the self-test.

### T044 [P] — `vocabulary.mjs`

**Files:** new `EV/vocabulary.mjs`, `EV/vocabulary.test.mjs`. **Proves:** SC-012's script.

**Test first,** on planted gate outputs and log folders: a clean pair writes a record with HEAD, the types and the actions of each of the three implementations. Exit 1 for: a last line that is not `GATE GREEN`; a line `PRESENTATION-CONFORMANCE` missing; one there
twice; the fixture's line without one of the eight types or one of the ten actions; a line whose `findings` is not 0. The test reads no log of a real run.

**Implement:** `node specs/krate-demo-phase17/evidence/vocabulary.mjs <gate output> <gate output> [--out <file>]`, default `EV/records/vocabulary.json`. It finds the log folder in the last lines of each output as `tools/run-gate.js` prints them, and reads every shard log there.
The type and action words come from `SH/presentation_contract.h` or the contract's schema files, not from a copy. **Gate:** EV.

### T045 [P] — `off-tree.mjs`, lane O17

**Files:** new `EV/off-tree.mjs`, `EV/off-tree.test.mjs`. **Proves (rules):** SC-024, SC-025, SC-028's warnings.

**Test first:** (1) the targets of the OFF tree are exactly `profundum_tests seraphis_tests shared_tests`; any other word in the constant fails, a bundle target above all. (2) The OFF tree needs `KRATE_PRESENTATION_API=OFF`; its install switches are read, never
set, and a changed value after the build is a failure. The ON tree needs the option ON and both switches OFF before and after. (3) The object folders to delete are the full names of the changed targets, below the tree, never the tree. (4) Each gate's log must
name `Profundum_PresetStatePaths`, `Seraphis_PresetStatePaths`, `Profundum_ProcessAllocatesNothing` and `Seraphis_ProcessAllocatesNothing` as run; a log without one is a failure. (5) A build log that does not name both `controller.cpp` files is a failure, because it
proves nothing about warnings. (6) Uncommitted files under `plugins/`, `dsp/`, `cmake/`, `extern/`, `tests/`, `apps/krate-demo/` or `CMakeLists.txt` are refused with exit 2.

**Implement** as `specs/krate-demo-phase13/evidence/off-tree.mjs`: capped builds, `tools/check-build-warnings.js` on each log, SC-024's filter with `--base <phase base> --share 4` through the profile, in the ON tree with `krate_demo_fixture_tests` and
`krate_demo_host_tests` added; then both `…_BlockRate_ReferenceFingerprint` cases by name in both trees and `tools/compare-block-rate-fingerprints.js` for each plugin. It never configures the OFF tree. Record: `EV/records/lane-o17/`. Last line `lane-o17: PASS …`.
**Gate:** EV. Deferred to the main loop at close: run `node specs/krate-demo-phase17/evidence/off-tree.mjs`.

### T046 [P] — `lane-a17-asan.mjs`, lane A17

**Files:** new `EV/lane-a17-asan.mjs`, `EV/lane-a17-asan.test.mjs`. **Proves (rules):** SC-016.

**Test first:** the refusals (an install switch not OFF or changed after the build, the option not ON, a busy machine) are exit 2; a planted log with one `ERROR: AddressSanitizer` is red; a planted log with fewer cases than expected is red; the filters are
`[presentation][lifecycle]` and `[presentation][conformance]` for the two plugins, and `[krate-demo][lifecycle]` and the case `KrateDemoFixture_PresentationConformance` for the fixture, each with the timing exclusions, and the seeded negatives are not in it.

**Implement** on the models `lane-a13-asan.mjs` and Phase 11's `asan-lifecycle.mjs`: configure `build-asan` with ASan and the option ON and both install switches OFF, read them back; one capped build of the three test executables, Release with debug information; the ASan
runtime on PATH; the cases through the profile and `run-gate.js`. Record: `EV/records/lane-a17/`. Last line `lane-a17: PASS … 0 reports`. **Gate:** EV. Deferred to the main loop.

### T047 [P] — `lane-b17-build.mjs`, lane B17

**Files:** new `EV/lane-b17-build.mjs`, `EV/lane-b17-build.test.mjs`. **Proves (rules):** SC-029.

**Test first:** exit 2 when code is uncommitted, when A17 has not passed for HEAD, when an install switch of a tree it builds in is not OFF, or when the machine is busy. Red when: the bundle check does not exit 1 on an ON bundle or 0 on an OFF bundle; pluginval does not
exit 0; the two listings differ in one entry; a switch reads other than OFF after the builds. pluginval gets the bundle by path from the ON tree and a redirected `APPDATA`. The tree it deletes at the end is only `F:/tmp/krate-demo-phase17/off-bundles`, by that name.

**Implement** plan 10, "B17", on the model `lane-b13-build.mjs`. ON: `Profundum`, `Seraphis`, `krate_demo_host`, `KrateDemoFixture` in `build/krate-demo-probes`. OFF: the two bundles in a tree of its own that the script configures with the option and both switches OFF and
with the dependencies of the present tree's `_deps`, so nothing is downloaded. The listing covers the system VST3 folders and `ProgramData\Krate Audio`, reads names, sizes and times only, and stays local (`listing-*.json`, `.gitignore:112`).
Record: `EV/records/lane-b17/`. Last line: `lane-b17: PASS ..., system folders identical, install switches OFF`. **Gate:** EV. Deferred to the main loop.

### T048 [P] — `lane-w17.mjs`, lane W17

**Files:** new `EV/lane-w17.mjs`, `EV/lane-w17.test.mjs`. **Proves (rules):** SC-030, the window half of SC-033.

**Test first,** in a temporary git repository with four planted record folders: `--check` exits 2 when one of `specs/krate-demo-phase11/evidence/records/lane-{b11,w11}` and `specs/krate-demo-phase13/evidence/records/lane-{b13,w13}` has an uncommitted change. `--judge`
fails for: a record that did not pass; one that names another HEAD; 27 or 37 answers; a "no"; a hash that is not the PNG's; a missing or red `fixture-window.json`, or one of another HEAD. It copies the four folders without `listing-*.json`, compares the copy with the original, and then
restores, also after a failed judgement. `--restore` brings back a changed, a deleted and a newly created file, and touches nothing outside the four folders: `git restore` for tracked files, and deletion only of files that
`git ls-files --others` lists inside them, one by one.

**Implement** plan 10, both "W17" entries, and spec "Lane W17, step by step". The scripts of Phases 11 and 13 are called by the main loop, not changed and not copied. `--fixture` refuses unless B17 passed for HEAD, then runs `npm run test:host --
tests/host-real/presentation-fixture.test.ts` in `apps/krate-demo` with the two path variables of plan 7.1 and `KRATE_DEMO_PRESENTATION_EDITOR=1`, and writes `fixture-window.log` and `fixture-window.json`. Record: `EV/records/lane-w17/`. Last line of `--judge`:
`lane-w17: PASS 28 of 28 and 38 of 38 frames judged yes, records of Phases 11 and 13 unchanged`. **The test never calls `--fixture` and never touches the real record folders.** **Gate:** EV. Deferred to the main loop.

---

## G6 — The helper's modules [P]

Each task fills the placeholder bodies of its own `.cpp` (T051: two). Seraphis' file is the base (PD1); Profundum's better parts and the rows of FR-013 and plan 3.12 are merged in. Comments move with the code. Nobody builds. A task checks its file by reading it against its header and against the
red cases of G5, and runs `node tools/lint-audio-thread-allocations.js`, `node tools/lint-presentation-api-guard.js` and `node tools/lint-option-menu-popup.js`. The group's gate builds; its fixer corrects compile errors in the file that owns them.

### T050 [P] — Table, model, schema document

**Files:** `H/presentation_element_table.cpp`. **Red cases:** T040. **Proves:** FR-005, FR-006, FR-009.

Plan 3.1 with all its bullets. `checkElementTable` tests in the order of `TableRule` and reports every problem, not only the first. `ElementModel` precomputes parents, groups, panels in table order, the innermost panel around each row and the element index. `schemaDocument` gives the union
of the action types over the elements in contract order and the related parameters from `ParameterText::semanticId`. `capabilityDocument` gives what the table declares, with `demo_focus` as the one highlight style and the six operations that need no editor. The text must reproduce both committed listings.

**Done by the main loop on 2026-12-26.** The task stopped on the panel's actions (plan 3.1, now corrected to FR-014 and P13 DS6). The file is written, the seven `[presentation][helper]` cases
are green, and `tools/lint-odr.js` reads `Outer::Inner` as a nested name (`4ee029324`).

### T051 [P] — View state and operations

**Files:** `H/presentation_view_state.cpp`, `H/presentation_operations.cpp`. **Red cases:** T040, T042. **Proves:** FR-006, FR-058's state, FR-031's store.

Plan 3.2: visible = every tab above is selected in its own group; a collapsed panel does not hide its content; `select` needs the group's parent visible. Plan 3.3: Seraphis' class under the new names, 256 open, 256 kept, `isStillOpen`, identifiers that only rise.

### T052 [P] — Bindings

**Files:** `H/presentation_bindings.cpp`. **Red cases:** T041, T042. **Proves:** FR-057, FR-058's covered part.

Plan 3.7, all bullets: one walk with the chain of containers, the nearest label and the custom-view name; a row binds only when exactly one view passes its whole key; rectangles read at each use through the container chain; the segment, the union; `shownPart` with panels in drawing order; `cutAway` for the four
sides, empty, whole and `nullopt`. For Seraphis' drawer it must equal `bottom = min(bottom, drawer.top)`.

### T053 [P] — Menus

**Files:** `H/presentation_menus.cpp`. **Red cases:** none of its own in `shared_tests`; both plugins' menu cases in G7 and G8. **Proves:** FR-010, FR-013 row 4 (with T057).

Plan 3.8. The two copies differ only in the plugin's name. Everything stays with its comments: alpha 254, the probe session that learns VSTGUI's private modal session, `popup` with a completion callback, `storedSession_`, unregistering in the destructor. `makeEditorLook` reads the colours and the font
by the names in `LookNames`.

### T054 [P] — Overlays

**Files:** `H/presentation_overlays.cpp`. **Red cases:** the highlight and tooltip steps of T042; the look itself through both plugins' cases in G7 and G8. **Proves:** FR-010, FR-017's helper half.

Plan 3.8: `PresentationHighlightView`, `PresentationTooltipView`, `layoutTooltip`, from Seraphis' copy without a change of what is drawn. No third view class.

### T055 [P] — The facade

**Files:** `H/presentation_editor.cpp`. **Red cases:** T042. **Proves:** FR-013 rows 5 to 7, FR-058, FR-011's `rebindRows`.

Plan 3.9: reads the view state from the live views, never from a request; the overlay order looked up at each insertion; tooltip texts read once in the constructor; `movePanelTo` asks first for the shown part, at the asked position, of every highlighted element, of the tooltip's and of the open menu's, then
calls the adapter (not with `holdPanels`), then compares `panelIsExpanded` and the live rectangle with `panelArea`. Two highlights of the same row are one mark. Every view change calls `PresentationUiThreadCheck::note()`.

### T056 [P] — The service

**Files:** `H/presentation_service.cpp`. **Red cases:** `Shared_PresentationTableCheck` (refused table), T021. **Proves:** FR-007, FR-009's running half, FR-013 row 3.

Plan 3.5: `SE/src/controller/presentation_service.cpp:68-164` with the three changes named there. `editorOpened` serves the last editor and releases one that is still served; `editorClosing` does nothing unless the pointer is the served one, which it compares and never dereferences. Lock order and release order as stated in 2.3 and 3.5.

### T057 [P] — The provider

**Files:** `H/presentation_provider.cpp`. **Red cases:** T040, T042, T021. **Proves:** FR-007, FR-008, FR-013 rows 1, 2, 4 and 9, FR-058's `panel_not_moved`.

Plan 3.4 with 2.3, 2.4 and section 5: Seraphis' provider with groups, panels and rows in place of `page`, `tab` and `drawer`; the eight contract steps on the calling thread; the tick in its six steps, an operation applied only when `isStillOpen`; ended operations reported outside all locks; deferred updates triggered in
`onEditorOpened` before the first bind; the description order of 3.4; `panel_not_moved` and `panel_shape_not_served`. No parameter edit call. No exception leaves the file.

**Gate of G6:** NATIVE. Expected reds: G3's two. After it `git grep "PLACEHOLDER(T05" plugins/shared` finds nothing.

---

## G7 — Seraphis on the helper (sequential)

The plugin does not build between T060 and T062. T062 makes the group's first build. A visible difference that is not in FR-013 or plan 3.12 is a stop.

### T060 — Seraphis' declarations and adapter

**Files:** `SE/src/controller/presentation_schema.{h,cpp}`, `SE/src/controller/presentation_parameter_texts.h`; new `SE/src/ui/presentation_adapter.{h,cpp}`. **Proves:** FR-012's "kept" and "new", FR-057's half for Seraphis.

- `presentation_schema.h` keeps only `presentationTable()` and the declarations of the class tests. `presentation_schema.cpp`: row builders and the table (declarations), then the class tests, the `ElementTable` and `presentationTable()`, in this order (FR-018 counts by it).
- 128 rows with the helper's keys: a control tag with `inside.container = isDrawer` and `childOfContainer` 0 to 6, or `outsideContainer`; class tests for the four view types. `ViewPlace`, `ViewKeyKind` and `ViewType` go. The sentence about elements under the open drawer and a header switch's extra sentence move from `description` to `note`. Group `drawer`,
  panel `drawer`, the browser row marked.
- The parameter texts: correction 1, nothing else.
- `Seraphis::UI::PresentationAdapter final : public EditorAdapter`, whole file inside the guard: plan 3.11, second bullet. It finds its own frame's drawer, handle and tab strip, and no browser is ever removed from a frame.
- No ID, text, order, capability, `maxHighlights` or `schemaRevision` changes.

### T061 — Seraphis' controller, CMake, deletions

**Files:** `SE/src/controller/controller.{h,cpp}` (inside the guard), `SE/CMakeLists.txt` (:63-87); **deleted:** `SE/src/controller/presentation_{provider,operations,service,test_seams}.{h,cpp}`, `SE/src/controller/presentation_view_state.h`,
`SE/src/ui/presentation_{bindings,editor,menus,overlays}.{h,cpp}`.

The member is `std::unique_ptr<Krate::Plugins::Presentation::PresentationService>` with `presentationTable()` and a lambda that makes the adapter. Calls get the new names (`startService`, `stopService`, `editorOpened`, `editorClosing`, `presetBrowserOpening`, `invokeTransport`, `setReceiver`). `openPresetBrowserIn`, `forgetPresetBrowser` and the
`performEdit` echo guard stay. CMake: five sources, `krate_presentation_helper` PUBLIC in place of `krate_presentation_vst3`. The text outside the guard does not change by one character.

### T062 — Seraphis' tests follow, the roster, the table case

**Files:** `SE/tests/unit/presentation/presentation_{oracle,session,test_access}.{h,cpp}`, the existing `presentation_*_test.cpp` and `presentation_conformance_checks.{h,cpp}` as far as they name moved types, `SE/tests/unit/controller/custom_view_test.cpp` (:2021-2115), `SE/tests/CMakeLists.txt`. **Proves:** SC-006, SC-010, FR-015, FR-017.

1. **Edits are limited to** includes, `Presentation::` instead of the plugin's namespace, `PresentationTestAccess`, the key words in the oracle, and `holdDrawer` → `holdPanels`. The access class keeps its functions for the cases and defines `Krate::Plugins::Presentation::PresentationTestAccess` once in this executable. **An assertion that has to change is a stop.**
2. The oracle includes `H/presentation_element_table.h` (key words) and `H/presentation_overlays.h` instead of `controller/presentation_schema.h`; its class tests are its own `dynamic_cast` functions (PD8).
3. **Failing first, then green:** `Seraphis_PresentationTable` (`[seraphis][presentation]`, in `presentation_schema_test.cpp`): `checkElementTable(presentationTable())` is empty, and the open editor's `unboundRows()` is empty. Show it red once with a wrong tag bound through the access class, inside the case as its seeded negative.
4. Roster: the product part and its negatives do not change. The presentation part says: no view class in a `presentation_*` header of the plugin, only `EditorAdapter` as a base there, and each header whole inside `#if KRATE_PRESENTATION_API`. Its seeded negatives: a view class in such a header, a header with a line outside the guard.

**Verify:** one capped build of `seraphis_tests`; the filter `'[presentation]~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]'` on `seraphis_tests` green; `Seraphis_PresentationSchemaRevision` green with `git diff` of `SE/tests/data/` empty.

### T063 — Seraphis' record

**Files:** new `EV/test-edits.md` (Seraphis' part). **Proves:** FR-015's list.

One line per changed test file: what changed and why no assertion lost meaning. Then `node tools/lint-odr.js`; `node specs/krate-demo-phase17/evidence/line-count.mjs --base <phase base>` reports no machinery for Seraphis; quote its "rest" beside 917.
`git grep` finds none of the deleted class names in namespace `Seraphis`.

**Gate:** NATIVE. Expected reds: G3's two.

---

## G8 — Profundum on the helper (sequential)

### T070 — Profundum's declarations and adapter

**Files:** `PR/src/controller/presentation_schema.{h,cpp}`, `PR/src/controller/presentation_parameter_texts.h`; new `PR/src/ui/presentation_adapter.{h,cpp}`. **Proves:** as T060, for Profundum.

147 rows with the helper's keys: tag, custom-view name or label, with today's `anchor` as `inside.label`, and a class test for each of the 13 `ViewClass` words that a row needs. The envelope display keeps its seven parameters; `section.motion` and `section.morph_modulation` are `UnionOfChildren`; the groups are the five pages at top level and the tabs under
`page.advanced`; no panel; the browser row marked. `ViewKeyKind` and `ViewClass` go. Order of the file as in T060. `Profundum::UI::PresentationAdapter`: plan 3.11, first bullet: `selectSegment` calls `showPageAndTab(page, tab)`, then `valueChanged()` on both strips.
No ID, text, order, capability, `maxHighlights` or `schemaRevision` changes.

### T071 — Profundum's controller, CMake, deletions

**Files:** `PR/src/controller/controller.{h,cpp}` (inside the guard), `PR/CMakeLists.txt` (:84-108); **deleted:** the nine units of T061 under `PR/src/`.

As T061. `showPageAndTab`, `presetBrowserIsOpen`, `closePresetBrowser` and `openPresetBrowser` stay. This task changes names only; the two-editor change is T073's.

### T072 — Profundum's tests follow, the table case

**Files:** `PR/tests/unit/presentation/presentation_{oracle,session,test_access}.{h,cpp}`, the existing `presentation_*_test.cpp` and `presentation_conformance_checks.{h,cpp}` as far as they name moved types, `PR/tests/CMakeLists.txt`; `EV/test-edits.md` (Profundum's part). **Proves:** SC-006, FR-015.

Items 1 to 3 of T062 for Profundum, with `Profundum_PresentationTable` (`[profundum][presentation]`).

**Verify:** one capped build of `profundum_tests`; the whole `[presentation]` filter on `profundum_tests` green except `Profundum_PresentationTwoEditors`, which T073 repairs. `Profundum_PresentationQueuedAfterClose` is green, through the helper alone. The listing is byte-equal and `git diff` of `PR/tests/data/` empty.

### T073 — Two editors on one controller

**Files:** `PR/src/controller/controller.{h,cpp}` (inside the guard). **Red case:** `Profundum_PresentationTwoEditors`, quoted red first. **Proves:** SC-008, FR-013 row 3, PD5.

Plan 3.11, "Profundum with two editors", items 1 to 3: `didOpen` closes and forgets another open editor's browser before `activeEditor_` is set, and calls `showPageAndTab(0, 0)` when the new frame is complete; `willClose` calls `editorClosing(editor)` first, and for an editor that is not the active one
`forgetViewsIn(const VSTGUI::CFrame&)` clears only the pointers whose view lies in that frame, then returns; the function head uses `#if … #else … #endif` as `SE/src/controller/controller.cpp:476-482`, so the OFF text stays as it is.

**Verify:** both cases of T021 green by name; their output appended to `EV/records/red-fr016.txt` under "after"; the whole `[presentation]` filter of `profundum_tests` green; `node tools/lint-odr.js`; `line-count.mjs` reports no machinery in either plugin; quote "the rest" beside 842.

**Gate:** NATIVE. Expected reds: none.

---

## G9 — The fixture's section and the identifier rule (sequential)

### T080 — The pinned tests say nine and 3 (red)

**Files:** `FX/tests/fixture_schema_test.cpp` (:33, :158), `FX/tests/fixture_state_test.cpp` (the complete state), `apps/krate-demo/host/tests/presentation_test.cpp` (:451-454), `apps/krate-demo/tests/host-real/metadata-fixture.test.ts` (:45-48, :240-241),
`apps/krate-demo/tests/unit/authoring-presentation.test.ts` (:95), `…/catalog-complete.test.ts` (:210-211), `…/reference-files.test.ts` (:287-288). New `EV/records/red-fixture-section.md`. **Proves:** the red half of SC-033.

The new element everywhere: `main.header_section`, type `section`, label "Header", no parent, actions `highlight` and `clear_highlight`, no `expanded` in its state; the revision is 3. The case `KrateDemoFixture_GatedSchemaHasEightElements` becomes `…HasNineElements`. An added assertion in the state test: a change that sets `expanded` on the section is answered
`unsupported_action`. No other assertion changes.

**Verify:** capped builds of `krate_demo_fixture_tests`, then `krate_demo_host_tests`, one after the other; the changed cases red by an assertion, by name; the three unit tests red with `npx vitest run tests/unit/authoring-presentation.test.ts tests/unit/catalog-complete.test.ts tests/unit/reference-files.test.ts`; the host command of plan 7.1 red.
Copy the failing lines into the record.

### T081 — The section

**Files:** `FX/src/fixture_ids.h` (:33), `FX/src/fixture_provider.cpp` (:85-117), `FX/src/fixture_controller.cpp` (:413-456 and the list of view names); new `EV/xslt/fixture-header-section.xsl`, `EV/xslt/apply.ps1`; through the sheet `FX/resources/editor.uidesc`, `FX/resources/probe/editor.uidesc`. **Proves:** FR-056.

1. Plan 3.16's table. The `ElementSpec` stands after the eight of today and before the probe variant's. The view is a plain `CView` made for its custom-view name.
2. Plan 9.2: the sheet, and `apply.ps1` with `XslCompiledTransform`, which writes UTF-8 without a byte order mark, a line break after the declaration and at the end, and CRLF. It refuses when `main.header_section` is already in the file. The two files are changed only by it.
3. No `krate_presentation_helper` in the fixture; it stays an independent implementation (DS2).

**Verify:** capped builds of `KrateDemoFixture`, `krate_demo_fixture_tests`, `krate_demo_host`, `krate_demo_host_tests`, one after the other; T080's native cases and the host command green; `node --test apps/krate-demo/fixture-plugin/tests/fixture-isolation.test.mjs` green (rule 16 compares the two files line by line).
The unit tests that read the snapshot stay red until T082.

**Added 2026-12-26 (main loop):** `FX/tests/fixture_test_support.cpp` (`requireStateEqualsViews` knows the elements by name; it got the section: visible with the editor, no `expanded`) and, in `FX/tests/fixture_state_test.cpp`, the case
`KrateDemoFixture_SectionHighlightSurvivesTabSwitch` (red without the section in `selectTab`'s exemption, green with it). No assertion was loosened. Both native targets green: 47 and 100 cases.

### T082 — The snapshot

**Files:** `apps/krate-demo/tests/fixtures/demo-files/fixture-reference/{plugin-metadata.json,README.md}`; new `EV/records/snapshot.md`. **Proves:** SC-033's snapshot sentences.

From `apps/krate-demo`, twice, with `<proj>` = `F:/tmp/krate-demo-phase17/fixture-snapshot-1` and `-2`, both new:

```bash
node src/cli/main.ts init <proj> --module F:/projects/iterum/build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3
node src/cli/main.ts metadata <proj> --host F:/projects/iterum/build/krate-demo-probes/bin/Release/krate_demo_host.exe --sidecar tests/fixtures/metadata/fixture-sidecar.json
```

`cmp` of the two `metadata/plugin-metadata.json` is silent. Copy one to the snapshot's path, put its SHA-256 and the record's path into the README (:13-14). The record has the commands, both hashes and what changed against the old snapshot: the revision and the one element.

**Verify:** `npm test`, `npm run typecheck`, `npm run lint` green; `git diff --stat` is empty for `apps/krate-demo/tests/fixtures/authoring/` and for the fixture's `demo.json`. Delete the two project folders by full name.

### T083 — Element identifiers in the names lint

**Files:** `tools/lint-demo-plugin-names.js`. **Proves:** SC-023, FR-049 to FR-051.

**Test first:** extend the self-test with every row of plan 3.17's last list: five hits, four clean cases, three exit-2 cases, and quote it red.
**Implement** `elementIds(root)`, `stringLiterals(relPath, text)` and `findIdHits(...)` as plan 3.17 states them: the listing with the highest `r<N>` of each plugin; `kElements` of `fixture_provider.cpp` through its constants, the block of the probe variant included, at least nine entries outside that block; `targetFiles` minus
`apps/krate-demo/authoring/FORMAT.md`; whole tokens for identifiers with a dot, whole literals for those without. The plugin-name rule stays as it is. The last line ends with `(<files> files, <n> plugin names, <m> element identifiers)`.

**Verify:** `--self-test` and the plain run exit 0 with `m` above 500. Then SC-023's four plantings in a copy of the tree below the task's scratch folder, each a hit; quote them in the notes. **If the real tree has a hit, STOP AND SURFACE** with the file and the identifier: `apps/krate-demo/src/` and
`host/src/` may not change in this phase.

**Gate:** NATIVE, ORCH, TOOLING. Expected reds: none.

---

## G10 — The frame of the probe (sequential)

### T090 — Walker and probe headers

**Files:** new `TH/presentation_frame_walker.h`, `TH/presentation_conformance_run.h`, `TH/presentation_conformance_{interface,sweep,highlight,operations,schema,lifecycle,threading}.h`, `TH/presentation_conformance_probe.h`. **Proves:** FR-019 to FR-021, FR-037; it freezes the signatures.

1. **The walker's header:** all types and both signatures of plan 3.13; the two bodies are `// PLACEHOLDER(T110)`.
2. **`…_run.h`, complete:** every type of plan 3.14 (`ConformanceFinding` comes from the walker's header); `kConformanceChecks` with one entry per name of the table there, in its order, each with its group and `isDue`; `checksNotRun`; `namespace detail` with the merged `ConformanceClient` of both plugins' `presentation_conformance_checks.{h,cpp}`: request,
   wait with the hang guard, raw events, decode. Its `REQUIRE`s become `stopCheck(finding)`, a private exception caught at the border of each check. **One function makes every comparison:** it adds to `checks` first, then compares; an unknown name fails at once. `detail::ProbeRun` holds hooks, client, report, schema, capabilities and the scope guard of plan 3.14 (ends
   notes, joins threads, removes the observer, closes the editor, terminates last).
3. **The frozen part functions,** each in its header with a placeholder body `// PLACEHOLDER(T11x)`: `interfaceChecks(ProbeRun&)`; `sweepOnce(ProbeRun&, SweepScope)` with `SweepScope { All, HighlightsOnly }`, which runs `All` at most once per `ProbeRun`; `highlightsAtPlace(ProbeRun&, …)` and `highlightRules(ProbeRun&)`; `operationChecks(ProbeRun&)`;
   `schemaChecks(ProbeRun&)`; `lifecycleChecks(ProbeRun&)`; `threadingChecks(ProbeRun&)`. The sweep calls `highlightsAtPlace` at each place while its elements are in sight.
4. **`…_probe.h`, complete:** the five `run…Group` functions of plan 3.14 and `runHighlightChecks(hooks, report)`, each with a `ProbeRun` of its own, `checksNotRun` at the end and its answer as findings `checks.not_run`; `runPresentationConformance`, which uses one `ProbeRun` for all groups and asks for the three names of the row "any";
   `checkPresentationConformance`, which prints the one line `PRESENTATION-CONFORMANCE {…}` and then asserts 0 findings, naming each finding. An empty hook that a due check needs is a finding `hook.missing` with the hook's name; an unset `zoom` is one too, `NoZoom` is not.
5. No include of a plugin, of the helper or of the fixture; no element identifier; no sleep; the only wall-clock value is `hangGuard{10'000}`.

**Failing test first:** T100 to T106 are the tests; until the parts are filled `checks.not_run` makes the fixture's case red. **Verify:** T091's build.

### T091 — The fixture's conformance support

**Files:** `FX/tests/CMakeLists.txt`; new `FX/tests/fixture_conformance_support.{h,cpp}`; new placeholder files `FX/tests/fixture_conformance_test.cpp`, `FX/tests/fixture_frame_list.h`, `FX/tests/fixture_conformance_negatives_{interface,behaviour,schema,lifecycle,threading,hooks}_test.cpp`. **Proves:** FR-039's wrapper.

1. CMake: the eight `.cpp` files. The list there is written out by hand; nothing is globbed.
2. `conformanceHooks(FixtureSession&)`: the sixteen hooks over `FixtureSession`, `FixtureTestAccess`, `FixtureLockProbe`, `FixtureUiThreadCheck` and the seams that exist (`failApplyOn`, `clock`, the receiver's `onEvent`). `zoom = NoZoom{}`. The walk hook takes the list of `fixture_frame_list.h`. The one tooltip text is written by hand.
3. `BrokenFixture`: an `IPresentationTransport` in front of the real one that changes one answer or one event, plus a function to replace a hook. For the negatives with two popups and two tooltips it adds a made-up second one to the schema and the state.
4. `struct Negative { std::string_view name; std::string_view group; std::string_view expectedCheck, expectedElement; std::function<void(BrokenFixture&)> breakIt; };`, `runNegatives(std::span<const Negative>)`: the group unbroken once per case with 0 findings, then one `DYNAMIC_SECTION` per row that runs the broken group and expects the named check, and the element when one is
   given, among the findings. Each negatives file defines one function that returns its table; the six declarations are in the support header, and the placeholders return empty tables.
5. ODR search for `BrokenFixture`, `Negative`.

**Verify:** one capped build of `krate_demo_fixture_tests` without a warning; its present cases green.

### T092 — The oracles' walk, the plugins' CMake lines

**Files:** `PR/tests/unit/presentation/presentation_oracle.{h,cpp}`, `SE/tests/unit/presentation/presentation_oracle.{h,cpp}`, `PR/tests/CMakeLists.txt`, `SE/tests/CMakeLists.txt`; new placeholder `presentation_conformance_test.cpp` in both `tests/unit/presentation/`; `EV/test-edits.md`. **Proves:** FR-032's product side.

1. `[[nodiscard]] FrameWalk walkLiveEditor(VSTGUI::CFrame& frame);` in each oracle: it turns the oracle's own hand-written rows into `FrameListEntry` values, adds one entry with a reason for each view that is deliberately no element (the reasons of today's "views without a row" checks), and calls `walkFrame`. It uses the oracle's own class tests. It names none of the things that rule 3 of plan 7.7
   forbids.
2. CMake: one line per plugin for the placeholder file, which holds its includes and one comment, inside the guarded list.

**Verify:** capped builds of `profundum_tests` and `seraphis_tests`, one after the other; `node tools/wrap-test-unity.js --check plugins`.

**Gate:** NATIVE. Expected reds: none.

---

## G11 — The fixture's case and the negatives [P]

Nobody builds. The group's gate shows these cases red against the placeholders of T090. Tags `[krate-demo][fixture][conformance]`. Each negative in the tables below is one row of its file; its comment names the row of FR-046, SC-013, SC-036 or plan 7.2 that it stands for.
**A break changes what the probe sees, never product code.** Every name in `kConformanceChecks` is expected by at least one row in these six files.

### T100 [P] — The fixture's case and its list

**Files:** `FX/tests/fixture_conformance_test.cpp`, `FX/tests/fixture_frame_list.h`. **Proves:** SC-011, SC-036's first sentence, the set comparison of FR-039.

- `fixture_frame_list.h`: nine elements by hand (identifier, parent, how to find the view), and one entry with a reason for each operable view that is no element. Rule 2 of plan 7.7: only the walker, VSTGUI and the standard library are included.
- **`KrateDemoFixture_PresentationConformance`** calls `checkPresentationConformance` with the hooks of T091: 0 findings. The report names all eight element types and all ten actions, and every name in `kConformanceChecks` outside the row "any" has a count above 0, except `schema.composite`.
- **`KrateDemoFixture_ConformanceNegatives_CoverEveryCheck`:** the set of `expectedCheck` over the six tables equals the set of names in `kConformanceChecks`, compared in both directions, with the missing names printed. Its own seeded negative takes one row out of a copy of the tables and expects that name.

### T101 [P] — Negatives: interface

**Files:** `FX/tests/fixture_conformance_negatives_interface_test.cpp`. Case `KrateDemoFixture_ConformanceNegatives_Interface`.

| Break | Expected check |
|---|---|
| a version range without major 1 is accepted | `discovery.version` |
| the second schema document differs in one label | `schema.equal` |
| an element has an identifier that breaks the rules | `schema.valid` |
| an unknown element is answered `element_unavailable` | `errors.code` |
| the higher step's error is returned | `errors.lowest_step` |
| a refused request selects another tab | `errors.state_unchanged` |
| the actual value is missing in `schema_revision_mismatch` | `errors.guard_values` |
| a query waits for the open operation | `queries.at_once` |
| `durationMs` 600001 is accepted | `bounds.limit` |
| a document holds an address; another holds a name from the caller's list | `bounds.forbidden_text`, twice |
| an operation name outside the eleven gets an answer | `bounds.unknown_operation` |

### T102 [P] — Negatives: behaviour

**Files:** `FX/tests/fixture_conformance_negatives_behaviour_test.cpp`. Case `KrateDemoFixture_ConformanceNegatives_Behaviour`.

| Break | Expected check |
|---|---|
| `select` completes and the old tab still shows | `tabs.selected` |
| a hidden popup still says `open` | `tabs.hidden_subtree` |
| two popups open; two tooltips visible | `popups.one_open`; `tooltip.one_visible` |
| a tooltip with another element's text | `tooltip.text` |
| `expand` completes and the panel is still collapsed | `panels.moved` |
| after `scroll_to` the reported `scrollFraction` is not the live view's | `scroll.in_view` |
| a highlight on the neighbour; one off by 0.5 design units; one right at 100 % and wrong at 200 % (with a made-up zoom hook) | `highlight.rect`, three times |
| the apply of one element fails during the sweep | `highlight.failed`, with that element |
| another default style | `highlight.default_style` |
| the old duration stays after a second `highlight`; an expired one stays; one stays after `clear_all_highlights`; one too many is accepted | `highlight.replaced`; `highlight.expired`; `highlight.cleared`; `highlight.maximum` |
| the state lies about one property; one element is left out | `state.equals_views`; `state.complete` |
| the terminal event before the state event; a second terminal event; a no-op sends a state event; a failed action is `completed` in its event; `action_completed` before the views change | `events.order`; `events.one_terminal`; `events.no_op`; `events.failure`; `events.after_views` |
| a valid change is applied beside an invalid one | `changes.atomic` |
| the reset leaves a panel expanded | `reset.defaults` |
| the new editor restores another tab | `restore.state` |
| an operation stays pending after its time; a cancel after the end says `alreadyTerminal: false`; the 257th is accepted; the oldest record is gone after 255; the second editor starts at 1 again | `operations.timeout`; `operations.cancel`; `operations.open_limit`; `operations.kept`; `operations.identifiers` |

### T103 [P] — Negatives: schema and walk

**Files:** `FX/tests/fixture_conformance_negatives_schema_test.cpp`. Case `KrateDemoFixture_ConformanceNegatives_Schema`.

An element without a view → `schema.element_shown`; a composite without children → `schema.composite`; a view without an element → `schema.view_without_element`; a view with a parameter that its element does not name → `schema.related_parameter`. Through a changed list handed to the walker: a view that no entry covers → `walk.view_without_entry`; an entry that finds no view →
`walk.entry_without_view`; an entry that finds two → `walk.entry_with_two_views`.

### T104 [P] — Negatives: lifecycle

**Files:** `FX/tests/fixture_conformance_negatives_lifecycle_test.cpp`. Case `KrateDemoFixture_ConformanceNegatives_Lifecycle`.

The status says "open" after the editor has closed → `lifecycle.status`; an editor operation is accepted without an editor → `lifecycle.no_editor`; an operation stays open over the close → `lifecycle.editor_closed`; the second editor starts on the tab the first one had left → `lifecycle.new_editor`; one call from the second thread returns `kResultOk` with an empty document →
`lifecycle.concurrent`; an event after shutdown → `lifecycle.after_shutdown`; the reference count is one higher at the end → `lifecycle.references`.

### T105 [P] — Negatives: threading

**Files:** `FX/tests/fixture_conformance_negatives_threading_test.cpp`. Case `KrateDemoFixture_ConformanceNegatives_Threading`.

One presentation lock on the audio thread → `audio.lock`; one view change off the UI thread → `audio.ui_thread`; the seeded violation does nothing, once for each of the two counters → `audio.counter_blind`; a parameter that moved → `audio.parameters`; a changed component state → `audio.component_state`; an edit sent to the host → `audio.host_edit`; a control that shows an old value after an automation →
`audio.automation`.

### T106 [P] — Negatives: hooks, guard, checks that did not run

**Files:** `FX/tests/fixture_conformance_negatives_hooks_test.cpp`. Case `KrateDemoFixture_ConformanceNegatives_Hooks`.

A hook that is empty → `hook.missing`, once for each hook that a due check needs, with the hook's name in the text; an unset `zoom` → `hook.missing`, while `NoZoom` gives none; an operation that never ends, with `hangGuard` at 200 ms → `wait.guard`, and the group goes on with its next check; a report in which one due check has the count 0 → `checks.not_run` with that name.

**Gate of G11:** NATIVE. Expected reds: the seven cases of this group that run the probe (see the table above).

---

## G12 — Walker and probe parts [P]

Each task fills the bodies of one header of T090. Nobody builds; the group's gate does. The base is both plugins' `tests/unit/presentation/presentation_conformance_checks.{h,cpp}`, merged; where they differ the stricter form is taken. Findings, not assertions (DS9). An operation is requested, waited for with the guard and compared; durations and timeouts pass on
`advanceClock`. A call from another thread uses the transport only, never a hook that touches a view. Code inside a plugin callback or on another thread never throws; it stores what it saw.
**If the fixture shows a real defect** (R5) it is repaired in `FX/src` by the gate's fixer and noted. The check is not weakened.

### T110 [P] — The frame walker

**Files:** `TH/presentation_frame_walker.h`. **Red cases:** T100, T103. **Proves:** FR-059.

Plan 3.13: every view counts but a plain `CTextLabel` and a plain `CViewContainer` (exact class) without tag, tooltip and custom-view name. `skipBelow` entries end the walk there. The four ways of `ShownAs`; the parameters of an entry, or the control's tag; the control's normalized value; the three `walk.*` findings. No coordinate and no address in a text.

### T111 [P] — Interface

**Files:** `TH/presentation_conformance_interface.h`. **Red cases:** T100, T101. **Proves:** FR-023 to FR-025.

The eleven checks of the group. For each pair of neighbouring steps of the contract's precedence that the schema allows, one request that breaks both. Every bound of the contract's table on both sides. While a mutating request waits for the next tick, each query is answered from the published snapshot.

### T112 [P] — The sweep

**Files:** `TH/presentation_conformance_sweep.h`. **Red cases:** T100, T102. **Proves:** FR-022, FR-026, FR-028, FR-029, the comparison of FR-035's parameter values around it.

One sweep over all places (each tab of each group, each panel position) and, at each place, over every element and action in sight: request, wait, compare. It feeds `tabs.*`, `popups.*`, `tooltip.*`, `panels.moved`, `scroll.in_view`, `state.*` and `events.*`, and calls `highlightsAtPlace`. A change of tab once by the host and once by `selectTabAsUser`. A second popup and a second
tooltip where the schema has them. The state is compared with `readViews` after each step, and inside the observer when an `action_completed` is delivered. No element and no action is left out; `types` and `actions` count what was used.

### T113 [P] — Highlights

**Files:** `TH/presentation_conformance_highlight.h`. **Red cases:** T100, T102; SC-014 in T120 and T121. **Proves:** FR-027.

`highlightsAtPlace`: groups of `maxHighlights`; while they are drawn, the five zoom steps and the scales 1.25 and 2 with `ZoomHooks`, or 100 % alone with `NoZoom`; each edge within 0.01 design units and 0.05 window pixels; the number of drawn highlights is right; no new request after a change of scale. An operation that fails is one finding `highlight.failed` with the element and the reason,
and no further finding follows from it. `highlightRules`: default style, replacement, expiry on the clock hook, `clear_highlight`, `clear_all_highlights`, the maximum, on elements that the sweep has seen succeed.

### T114 [P] — Changes, reset, restore, operations

**Files:** `TH/presentation_conformance_operations.h`. **Red cases:** T100, T102. **Proves:** FR-030, FR-031.

`changes.atomic`, `reset.defaults`, `restore.state` (in the same and in a new editor), `operations.timeout`, `.cancel`, `.open_limit` (the 257th), `.kept` (256), `.identifiers` (over the whole run and two editors).

### T115 [P] — Schema against the editor

**Files:** `TH/presentation_conformance_schema.h`. **Red cases:** T100, T103. **Proves:** FR-032.

Both directions over `walkEditor()`, collected over every place of the editor; each element in exactly one of the four ways; a composite only with children that show; `walk.*` findings are passed on; a related parameter that the view is not bound to.

### T116 [P] — Lifecycle

**Files:** `TH/presentation_conformance_lifecycle.h`. **Red cases:** T100, T104. **Proves:** FR-033.

The seven checks: the five editor operations and the other six before, with and after an editor; open operations over a close; a new editor in the default state; a second thread over open, close and shutdown; no event after shutdown; the reference count.

### T117 [P] — Audio and threading

**Files:** `TH/presentation_conformance_threading.h`. **Red cases:** T100, T105. **Proves:** FR-034 to FR-036.

First each counter counts one seeded violation, else `audio.counter_blind`. Then at least 1,000 operations from a second thread while a third runs `processBlock`; 0 locks there, 0 view changes off the UI thread. `audio.parameters`, `audio.component_state` and `audio.host_edit` over the complete sweep: the part calls `sweepOnce(run, SweepScope::All)`, which does nothing when it has already run,
and compares with the values taken before the first sweep. `audio.automation`: what the host set last shows in the live editor. Notes end before processing stops, on every path.

**Gate of G12:** NATIVE. Expected reds: none. After it `git grep "PLACEHOLDER(T11" tests` finds nothing.

---

## G13 — The products' cases, the guide, the source checks [P]

### T120 [P] — Seraphis' conformance case

**Files:** `SE/tests/unit/presentation/presentation_conformance_test.cpp`. **Proves:** SC-005, SC-014 for Seraphis. Tags `[seraphis][presentation][conformance]`.

- `hooksOf(PresentationSession&)`: the sixteen hooks over the session, the oracle and the access class. `walkEditor` only calls `walkLiveEditor`. `zoom` = the session's `setZoom` and `setContentScale`. `failApplyOn` binds the table with a wrong key for that row through `rebindRows`; `stopFailing` binds the real one. The editor is a real frame in the never-shown window.
  `forbiddenNames`: class names and tag names that the present checks forbid.
- **`Seraphis_PresentationConformance`** calls `checkPresentationConformance(hooks)`. The report names every element type and action of the plugin. The settings check of the session runs at the end, as in every presentation case.
- **`Seraphis_PresentationWrongKey`:** one static copy of the rows with a wrong key for one control of a drawer page. The `openEditor` hook binds it after every open. `runHighlightChecks` gives exactly one finding: `highlight.failed`, that element, `view_not_bound` in the text. With the real table: none.

### T121 [P] — Profundum's conformance case

**Files:** `PR/tests/unit/presentation/presentation_conformance_test.cpp`. **Proves:** SC-005, SC-014 for Profundum. Tags `[profundum][presentation][conformance]`.

As T120, with `Profundum_PresentationConformance` and `Profundum_PresentationWrongKey`. The conformance case also asserts that `schema.composite` counted at least the two sections. The wrong row is a control outside `section.motion` and `section.morph_modulation`.

*Both:* a finding on a product is repaired in the helper by the gate's fixer, with a row in plan 3.12. A change that a host can see is STOP AND SURFACE (R5).

### T122 [P] — The implementer's guide

**Files:** new `specs/krate-demo/contracts/presentation-implementers-guide.md`. **Proves:** FR-001, FR-044.

The eleven parts of FR-044 as `## 1. …` to `## 11. …`, in their order. It refers to the contract for rules and does not repeat them. **The form is frozen for T123:**
- part 1: a table `| # | SDK content | Name | Path |` with ten rows; the first six names are types in `presentation_contract.h`;
- part 3: a table whose first column has the ten error codes in backticks, with when a plugin returns each and whether the helper answers it;
- part 7: a table of the groups and their checks (all names of `kConformanceChecks`), a table of the hooks of FR-020 (sixteen rows, each with the member names of `PresentationConformanceHooks` it stands for), how to read a finding, how to leave the lint's list, and the sentence with **"short list"** that says what a further plugin writes by hand (identifier, parent, how to find the view) and that it is not copied from the element table;
- part 9: scroll containers, timed panels, and a panel that leaves no single rectangle (`panel_shape_not_served`), each with the phase that may add it;
- part 10: a table `| # | Principle | Held by |` with the ten design principles of addendum section 16;
- every path in backticks is relative to the repository.

### T123 [P] — The guide's check

**Files:** new `EV/guide.test.mjs`. **Proves:** SC-001, SC-021, FR-045.

`node --test`, each rule a function that is called first on a seeded negative: a missing path; a missing hook; a missing error code; a missing principle; a missing "short list" statement; a missing group or check; a seventh name that is no type. Hooks and check names are read from `TH/presentation_conformance_run.h`, error codes and types from `SH/presentation_contract.h`, never from a copy. Every path in the guide and in the
"Presentation API" sections of `PR/CLAUDE.md` and `SE/CLAUDE.md` exists. Every "Proved by" row of the contract that names Phase 17 is one of the 27 rows of FR-046, names a check that exists, and that check is an `expectedCheck` in one of the six negatives files.

**Expected in this group:** the rules on the guide's text may be red until T122 is done, and the rules on the contract rows and the `CLAUDE.md` files are red until T141 and T142. The seeded negatives all work. Quote both lists. **Gate:** EV.

### T124 [P] — The source checks

**Files:** new `EV/phase17-sources.test.mjs`. **Proves:** SC-002, SC-004, SC-007 (diff), SC-009 (through `line-count.mjs`), SC-015, SC-017, SC-022, SC-026, SC-034 (source half), FR-055.

One test per rule, **each called first on a seeded negative in memory**, then on the tree; a rule that has nothing to look at is a failure. Model: `specs/krate-demo-phase13/evidence/phase13-sources.test.mjs`, which is not imported, edited or run. The rules:
1. **CMake** (SC-002): the helper target only inside the option; `krate_demo_host`, `krate_presentation_vst3` and the fixture core do not link it; one negative each.
2. **The helper** (SC-004, first bullet): all its rules, the listing identifiers included.
3. **Plugins and `dsp/`** (SC-004): no include below `presentation/` from `src/processor`, `src/engine` or `dsp/`; no product call of a seam; the deleted files are gone; no view class outside the roster; no Win32 in guarded sources.
4. **Tests of this phase:** 0 uses of `ShowWindow`, `SendInput`, `mouse_event`, `keybd_event`; only the session creates a product controller or editor.
5. **Independence** (plan 7.7): rules 1 to 4 there, over all `TH/presentation_conformance_*.h` and the walker.
6. **The probe's time** (SC-017): no assertion on a duration, no sleep, one wall-clock value.
7. **Nothing moved** (SC-026): blocks resolved as OFF and compared with the phase base, comments and white space ignored; the empty-diff list; commits of another phase left out below `apps/krate-demo/` by their subject (PD9). SC-007: the two listings have no diff.
8. **Scope:** changed files since the phase base are inside rule 1, minus what `start.md` lists.
9. **Documents** (SC-022): the two plugin `CLAUDE.md` and the root one name the helper, the probe and the lint; `EV/compliance-statements.md` holds FR-048's statements; `compliance.md` holds them word for word as soon as it exists.
10. **Records:** `cases-before.txt` against `cases-after.txt`: a missing name must be in `test-edits.md` (SC-006); `EV/lanes.md` has an entry per lane.

**Expected in this group:** rules 9 and 10 are red until G14 and G15, and rule 3's part on the old check files until T131. Everything else is green. Quote both lists. **Gate:** EV.

**Gate of G13:** NATIVE. Expected reds: none. `node tools/lint-plugin-presentation.js` now exits 0 with `OK (9 plugins, 7 listed)`.

---

## G14 — The single calls go (sequential)

### T130 — Profundum

**Files:** `PR/tests/unit/presentation/presentation_{errors,schema,state,lifecycle}_test.cpp`, `PR/tests/CMakeLists.txt`; **deleted:** `PR/tests/unit/presentation/presentation_conformance_checks.{h,cpp}`; `EV/test-edits.md`. **Proves:** FR-022.

The six calls of Profundum in plan 7.4 go, each with the section that held only the call. The case stays with everything else it asserts. The check "views without a row" (`presentation_schema_test.cpp:241-279`) is replaced by the schema group. `test-edits.md` names, for each, the group and the check that hold it now. The two CMake lines go.
**Verify:** one capped build of `profundum_tests`; its `[presentation]` filter green.

### T131 — Seraphis

**Files:** `SE/tests/unit/presentation/presentation_{errors,schema,state,lifecycle,panel}_test.cpp`, `SE/tests/CMakeLists.txt`; **deleted:** `SE/tests/unit/presentation/presentation_conformance_checks.{h,cpp}`; `EV/test-edits.md`.

As T130, with Seraphis' seven calls and `presentation_schema_test.cpp:262-285`. **Verify:** one capped build of `seraphis_tests`; its `[presentation]` filter green.

### T132 — The list of cases

**Files:** new `EV/records/cases-after.txt`; `EV/test-edits.md`. **Proves:** SC-006.

`--list-tests "[presentation]"` of both executables, through the profile. Compare with `cases-before.txt`: every old name is there, or `test-edits.md` names it with the probe check that replaces it. No case is expected to go. The new names are listed: three per plugin (`…Table`, `…Conformance`, `…WrongKey`) and Profundum's two of FR-016.
`node --test specs/krate-demo-phase17/evidence/phase17-sources.test.mjs`: only the document rules are still red.

**Gate:** NATIVE. Expected reds: none.

---

## G15 — Integration (sequential, last)

### T140 — CI, the hook, the lint on a copy

**Files:** `.github/workflows/ci.yml` (after "Audio-thread allocation lints", :252-258), `.github/workflows/demo-ci.yml` (:276), `tools/hooks/guard-ci-gates.js` (after :72-73); new `EV/records/lint-copy.md`. **Proves:** SC-019, SC-020, FR-043, FR-054. Written, **not pushed**.

1. `ci.yml`: step "Plugin presentation lint (conformance probe present)", `--self-test`, then the check, with a comment on what it guards.
2. `demo-ci.yml`, job `native-windows`: `krate_presentation_helper` in the target list. Nothing else: the present steps run the new cases. The job's 60 minutes stay.
3. The hook: two entries, self-test and check.
4. SC-019: a copy of `plugins/*/tests`, the plugins' `CMakeLists.txt` and the list in the task's scratch folder. `--root <copy>` exits 0; with Profundum's call removed exit 1; with `profundum` added to the list exit 1. Record the three last lines. The real tree is never edited for this.

**Verify:** `node tools/lint-gate-mirrors-ci.js`; both files pass `npx --yes yaml@2.6.1 valid < <file>`; `node tools/lint-serial-test-runs.js`, `node tools/lint-test-scope.js`, `node tools/lint-tidy-scope.js`. **Gate:** TOOLING.

### T141 — The contract's proofs and pointers

**Files:** `specs/krate-demo/contracts/presentation-api.md`. **Proves:** FR-046.

Each of the 27 "Proved by" rows (:924-950) names after "Phase 17" the check of the probe that proves it, the three conformance cases and the negatives case. The line at :908 and the rows lose the old roadmap line numbers of Phase 17; the other phases' texts stay. "Packaging" (:1147) names `krate_presentation_helper` among the things only an ON build has and points to the guide. No rule, schema or
version changes.

**Verify:** `node --test specs/krate-demo-phase17/evidence/guide.test.mjs` green but for the `CLAUDE.md` rule; `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"` green.

### T142 — Documents and statements

**Files:** `plugins/profundum/CLAUDE.md`, `plugins/seraphis/CLAUDE.md`, the root `CLAUDE.md`; new `EV/compliance-statements.md`. **Proves:** SC-022, FR-047, FR-048, FR-017's document.

- Both plugin files, section "Presentation API": the new file list, that the machinery is in `plugins/shared/src/presentation/helper`, the probe, the lint, the gate command with this phase's profile. Seraphis' :88-92 says what FR-017 says.
- Root: one rule of at most ten lines beside the other per-plugin probes: a plugin with the Presentation API uses the helper and calls `checkPresentationConformance`; the lint and its list that only shrinks; a pointer to the guide.
- `compliance-statements.md`: FR-048's three statements (item 10 of add. 14.6 closes, and by what; D9 confirmed; `scroll_to` on a product plugin open until Phase 19 or 20); the table of `line-count.mjs` with a reason per file for each figure above its target (SC-009); the guarded change of PD5; the follow-ups. **The notes carry its text in full** and say that `compliance.md` must hold it word for word.
- `MANUAL.md`, `CHANGELOG.md` and `version.json` of the plugins do not change.

**Verify:** both `node --test` files of T123 and T124 green except the rule on `lanes.md`; `node tools/lint-serial-test-runs.js` and `node tools/lint-test-scope.js` green for the new command text. **Gate:** NATIVE.

### T143 — `lanes.md` and the PENDING-CI list

**Files:** new `EV/lanes.md`. **Proves:** the lane register. Form: `specs/krate-demo-phase16/evidence/lanes.md`. One entry per lane with SC ids, what the user does first, the exact command, the record, what passes, and what to do on a red.

| Lane | SC | First | Command | Record |
|---|---|---|---|---|
| O17 | 010, 024, 025, 028 | code committed; nothing else running | `node specs/krate-demo-phase17/evidence/off-tree.mjs` | `records/lane-o17/` |
| S17 | 005, 006, 012 | nothing else running | the command of plan 7.6, twice, with the phase base as `<ref>`; the two gate commands of the spec with `--out` at a new folder named after HEAD; then `node specs/krate-demo-phase17/evidence/vocabulary.mjs <gate output> <gate output>` | `records/suites/`, `records/vocabulary.json` |
| A17 | 016 | nothing else running | `node specs/krate-demo-phase17/evidence/lane-a17-asan.mjs` | `records/lane-a17/` |
| B17 | 029 | code committed; A17 passed | `node specs/krate-demo-phase17/evidence/lane-b17-build.mjs` | `records/lane-b17/` |
| W17 | 030, 033 | **the user** unlocks the desktop, turns notifications off and agrees to the session; B17 passed for HEAD; FFmpeg | the steps below | `records/lane-w17/` |
| CI | 031 | **the user** opens the one roadmap pull request | none | log lines in `compliance.md` |

W17 in order, each from the repository root: `node specs/krate-demo-phase17/evidence/lane-w17.mjs --check`; the same with `--fixture`; `node specs/krate-demo-phase11/evidence/lane-b11-build.mjs`; `node specs/krate-demo-phase11/evidence/lane-w11-window.mjs`; `node specs/krate-demo-phase13/evidence/lane-b13-build.mjs`; `node specs/krate-demo-phase13/evidence/lane-w13-window.mjs`; the main loop opens
all 66 PNG files and answers both `judgement.md` files; `node specs/krate-demo-phase13/evidence/lane-w13-window.mjs --judge`; `node specs/krate-demo-phase17/evidence/lane-w17.mjs --judge`. After a failure or an abort: `--restore`.

The file also says:
- **Order:** code committed, O17, S17, A17, B17, W17, CI. A change of code after a lane makes that lane and the later ones run again. Records are committed after W17, because the build lanes' records count only for the HEAD they name, and **no commit is made between W17's first and last step**.
- B17 builds product bundles and installs nothing: the switches of both trees are OFF. The user need not unload a plugin.
- **S17:** the largest shard time of the better run is not above the base's in `start.md`. Over the limit: SC-005's order of remedies (merge sweeps, then one case per group and the lint demands each group); no element, action or zoom step is dropped.
- When `start.md` records an early start: the row "B16 again before A16" (`specs/krate-demo-phase16/evidence/lanes.md`).
- Not needed, with the reasons of the spec: pluginval and `node tools/gen-screenshots.js` on the published build, the CPU lane, an authoring trial, voice files.
- **PENDING-CI** (SC-031): `demo-ci.yml`, job `native-windows`: helper built, the three conformance cases, the warnings check, the ON bundle as positive control. `ci.yml`, job `build-windows`: no presentation code in the published bundles. `ci.yml`, the job of the per-plugin lints: the new step. `demo-ci.yml`, job `orchestrator-windows`: ORCH again.

### T144 — Closing checks

**Files:** new `EV/records/closing.md`. No source change; a red is fixed by the closing gate's fixer in the file that owns it.

Run and quote the last line of each:
1. `git grep -n "PLACEHOLDER(" -- plugins tests apps/krate-demo` finds nothing of this phase; `node tools/wrap-test-unity.js --check plugins`.
2. The ten lints of SC-027; `node tools/lint-plugin-presentation.js --self-test` and the check; `node tools/lint-demo-plugin-names.js --self-test` and the check; `node tools/lint-gate-mirrors-ci.js`, `node tools/lint-test-scope.js`, `node tools/lint-tidy-scope.js`. `git diff --stat <phase base>` shows no existing baseline file.
3. `node --test "specs/krate-demo-phase17/evidence/*.test.mjs"` and `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"`, all green.
4. `node specs/krate-demo-phase17/evidence/line-count.mjs --base <phase base>`: exit 0; the figures agree with `compliance-statements.md`.
5. In `apps/krate-demo`: `npm test`, `npm run typecheck`, `npm run lint`, and the host command of plan 7.1 with `metadata-fixture.test.ts` only.
6. Reconfigure `build/windows-ninja` with the option ON and both installs OFF, so that the new files are in its database; `node specs/krate-demo-phase3/evidence/tidy-vacuity-check.mjs --db build/windows-ninja/compile_commands.json` exits 0, and the database has an entry for each of the ten helper sources, both adapters and each new test `.cpp`. The closing gate runs clang-tidy, one target
   after the other: `./tools/run-clang-tidy.ps1 -Target <shared|profundum|seraphis|krate-demo> -Base <phase base> -BuildDir build/windows-ninja -Jobs 4`, each with 0 warnings and more than 0 files (SC-028).
7. The list of deferred lanes with their commands, from `lanes.md`. Scratch folders of the agents under `F:/tmp/krate-demo-phase17/` are gone, each deleted by the task that made it.

**Gate:** the closing gate, all lanes. Expected reds: none.

---

## Notes for the comply step

- `compliance.md` holds `EV/compliance-statements.md` word for word and the table of `line-count.mjs`.
- Status until the lanes have run: SC-005 (time), SC-010 (OFF half), SC-012, SC-016, SC-024, SC-025, SC-028 (warnings), SC-029, SC-030 and SC-033 (window half) `pending-lane`; SC-031 `pending-ci`. No row passes on a script's unit tests alone.
- SC-008 needs `red-fr016.txt` and SC-033 `red-fixture-section.md` besides the green run.
- SC-006: the names in `cases-before.txt` are the reference, not a count.
