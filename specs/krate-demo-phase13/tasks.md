# Tasks: Krate Demo Phase 13, Panel Coverage on a Second Krate Plugin (Seraphis)

**Spec:** `specs/krate-demo-phase13/spec.md` (DS1 to DS14, FR-001 to FR-065, SC-001 to SC-043, Appendix A).
**Plan:** `specs/krate-demo-phase13/plan.md` (§0 corrections and VSTGUI faults, §2 architecture, §3 modules, §4 contracts, §6 safety, §7 tests,
§8 build and CI, §10 lanes, §11 R1 to R15, §12 PD1 to PD14).
**Contract:** `specs/krate-demo/contracts/presentation-api.md` v1.0, unchanged. **Roadmap:** `specs/Krate-demo-roadmap.md`, Phase 13.
**Date:** 2026-12-25. **Branch:** `feat/krate-demo`. HEAD at writing: `cc9928aec`.
**Status:** DRAFT task list. Nothing implemented. **Platform:** Windows only.

---

## How to read this file

- Groups run in order. In a group marked **[P]** the tasks run at the same time. Their file lists are pairwise disjoint. Each file is new
  in this phase: either the task creates it, or an earlier sequential task created it as a placeholder for exactly this task.
- Every edit of a shared file (a `CMakeLists.txt`, `controller.{h,cpp}`, an existing test, a document, the workflow) is in a sequential
  group.
- Each task is the executor's binding instruction. Where it names a section of `plan.md`, a PD or an SC row, **that text binds the
  task as if copied here**, as amended by "Corrections to the plan". Every bullet of an SC row the task proves is an assertion, and so is every
  sub-check of its Phase 11 counterpart (spec, the table before SC-001).
- **Canonical order: failing test → implement → zero warnings → tests pass.** There is no probe in this phase, so there is no exemption.
- Paths without a prefix are relative to `plugins/seraphis/`. `evidence/` is `specs/krate-demo-phase13/evidence/`. **P11** marks a number of
  Phase 11. "As in Profundum" means: Seraphis' own copy in namespace `Seraphis`. No Profundum file is changed, moved or included.
- **No `editor.uidesc` change**, so no XSLT. **No demo-file schema change**, so no `FORMAT.md` or example change. **No new test executable**, so
  no scan-root or tidy-script change. A task that finds it needs one of these STOPS AND SURFACES.
- Never commit, never push, never trigger CI. The main loop commits; the user opens the one roadmap pull request.

### Preconditions the main loop meets before the build stage

1. Phase 16's build stage has ended and is committed. At writing it has uncommitted work under `apps/krate-demo/` and in
   `.gitattributes`. No two phase workflows run in this working tree at the same time.
2. Spec, plan and this file are committed. The tree is clean except for `macos.txt` (the user's file) and evidence folders of other phases.
3. **Every commit of this phase has the words `phase 13` in its subject** (PD13). The scope check of T080 depends on it.
4. `apps/krate-demo/node_modules` exists.

### Dispatch instructions (read before converting this file into groups)

- **`native_targets`:** EMPTY. No agent builds the bundle target `Seraphis`. **`test_targets`:** `seraphis_tests`. **`plugins_touched`:** `seraphis`.
- **`args.gate_prefix`:** `node specs/krate-demo-phase13/evidence/test-profile.mjs`. Every run of `seraphis_tests` goes through it, because the
  existing editor cases do not redirect the settings folder (FR-053). T002 creates the file before the first native gate.
- **`args.build_tree`:** `dir` = `build/krate-demo-probes`; `configure` =
  `"C:/Program Files/CMake/bin/cmake.exe" -S . -B build/krate-demo-probes -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DSMTG_CXX_STANDARD=20 -DVSTWORK_BUILD_TESTS=ON -DVSTWORK_BUILD_KRATE_DEMO_PROBES=ON -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF -DGIT_EXECUTABLE="C:/Program Files/Git/cmd/git.exe"`.
- **`parallel=true`:** G2, G5, G6. **Sequential:** G1, G3, G4, G7, G8, G9, G10.
- **Gate per group:** G1, G2: none (`specs/` only). G3: ORCH. G4 to G8: NATIVE. G9: NATIVE (it edits `plugins/seraphis/CLAUDE.md`).
  G10: TOOLING, and the closing gate runs all lanes.
- **No gate lane reaches files under `specs/`.** So a task that writes an evidence script runs its own checks (rule 11) and quotes their last
  lines. T092 runs all of them together.
- **Planned stops** (the task returns blocked and writes nothing further): T001 (an uncommitted change in a watched folder, or a class name
  clash); T024 (the never-shown window gives no usable frame); any task that needs a frozen signature changed, a path outside rule 1, or a
  ruling that neither spec nor plan holds.

### Rules every task obeys (a task that breaks one is defective)

1. **Scope fence.** Only these paths change:
   - `plugins/seraphis/CMakeLists.txt`, `CLAUDE.md`, `src/controller/controller.{h,cpp}`, new `src/controller/presentation_*`, new
     `src/ui/presentation_*`;
   - `plugins/seraphis/tests/CMakeLists.txt`, the roster case in `tests/unit/controller/custom_view_test.cpp`, new `tests/unit/presentation/*`,
     new `tests/data/presentation-schema.r1.txt`;
   - `apps/krate-demo/src/engine/presentation-tracker.ts`, `apps/krate-demo/tests/unit/engine-presentation-{tracker,visible-changes}.test.ts`;
   - `.github/workflows/demo-ci.yml`, and `tools/hooks/guard-ci-gates.js` only if its lint asks;
   - `specs/krate-demo/contracts/presentation-api.md`, `specs/Krate-demo-roadmap.md`, `specs/krate-demo-phase13/**`.

   **Never:** the list of SC-034 (`resources/`, `src/{processor,parameters,preset,engine,update}/`, `src/plugin_ids.h`,
   `src/ui/drawer_container.*`, `tests/block_rate_baseline.txt`, `MANUAL.md`, `CHANGELOG.md`, `version.json`), `src/ui/edit_sub_controller.*`,
   `images/`; `plugins/profundum/`, `plugins/shared/`, `dsp/`, root `tests/`, `extern/`, the root `CMakeLists.txt`; any baseline file; another
   phase's evidence; `.claude/`; `macos.txt`.
2. **Never the user's real setup.** No test loads a plugin bundle at all. The controller is built in process. Every controller and editor of a
   presentation case comes from `PresentationSession`, which redirects the settings folder, seeds the update state, keeps the zoom in memory
   and uses temporary preset folders. No test writes to a system plug-in folder, `ProgramData` or the user's settings.
   Scratch is `F:/tmp/krate-demo-phase13/<a folder of the task's own>`; a task deletes only that folder, by its full name.
3. **Never a lane of the main loop.** No agent builds a bundle target, runs pluginval, `tools/gen-screenshots.js`, a lane script against the real
   trees, a recording, or a measurement longer than about five minutes. The task writes the script, tests its pure rules, and returns
   done with the note "deferred to the main loop at close: run `<script>`".
4. **The published build does not change.** Every line of product code this phase adds stands inside `#if KRATE_PRESENTATION_API`. With the option
   OFF the text of each existing source file is the phase base's.
5. **VSTGUI only.** No Win32 name in product code, no `IPlatformFrame::showTooltip`, no native menu. `windows.h` appears in
   `presentation_test_window.cpp` only. No `SendInput`, no posted window message, no `ShowWindow`, no `WS_VISIBLE`.
6. **Nothing about position or structure leaves the plugin:** no rectangle, coordinate, tag number, class name or address in a document,
   a reason text or an event.
7. **Frozen signatures.** The headers of T020 and T022 are frozen. A task adds private helpers in its own `.cpp` freely. A needed header change
   is STOP AND SURFACE.
8. **A red that is another module's defect** is named in the notes and left red. No assertion is loosened, no tolerance widened, no case
   hidden, skipped or tagged `[long]` or `[wallclock]` to pass.
9. **One heavy job at a time.** Builds: `"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target seraphis_tests -- -m:2 /nr:false`,
   only in sequential tasks and gates. **A [P] task never builds C++.** Several cases run only through
   `<gate_prefix> node tools/run-gate.js --share 4 --bin build/krate-demo-probes/bin/Release --filter '<filter>' seraphis_tests`; one case by name:
   `<gate_prefix> build/krate-demo-probes/bin/Release/seraphis_tests.exe "<name>"`. No tool call over 270 s: start detached and wait in
   calls of at most 270 s.
10. **Zero warnings**, ODR search before every new class or struct (`grep -rn "class <Name>\|struct <Name>" dsp/ plugins/`), and every new
    test `.cpp` except the window file wrapped with `node tools/wrap-test-unity.js`.
11. **Evidence scripts** are Node.js, use built-ins only, run nothing on import (`import.meta.main`), export their pure rules and exit with 0
    (passed), 1 (a check failed) or 2 (nothing started). Each task runs `node --check <file>` and `node --test <its .test.mjs>`.
12. **No AI, no network, no operating-system input** in any file of this phase.

### Lanes (referenced by every task)

- **NATIVE:** capped build of `seraphis_tests` in `build/krate-demo-probes`; `tools/check-build-warnings.js`; `run-gate.js` through the profile with
  `'~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]'` over the cases the change reaches; `lint-presentation-api-guard.js`,
  `lint-plugin-editor-baseline.js`, `lint-plugin-state-paths.js`, `lint-audio-thread-allocations.js`, `lint-option-menu-popup.js`,
  `lint-process-allocation-probe.js`, `lint-block-rate-probe.js`.
- **ORCH**, from `apps/krate-demo`: `npm ci`, `npm run typecheck`, `npm run lint`, `npx vitest run`, `npm run test:contracts`,
  `npm run check:no-ai`, `npm run check:plugin-names`.
- **TOOLING:** `node --check`, a tool's own tests or `--self-test`, a YAML parse, the workflow-text lints.
- **EV**, run by the task itself: rule 11's two commands.
- **Main loop only:** O13, A13, B13, W13, U13, B10, C10, B11, B12, C12, CI. T091 registers them.

### Corrections to the plan made in this list (binding; every assertion of plan §7 is kept)

1. **`off-tree.mjs` is a main-loop lane, "O13"**, not an agent run (plan §7.3 says "native, by an agent"). It makes two builds from emptied object
   folders and two full suite runs, which is over the five-minute limit for agents. It installs nothing and needs no user step. It runs first at
   the close.
2. **All headers and placeholder bodies come first** (T020, T022). Plan §7.4 grows the code module by module, which would leave one long chain.
   Now the red cases, the lane scripts and the modules run at the same time. The plan's reds still hold: the panel cases are red against a
   facade whose `setDrawerOpen` does nothing, and SC-024 is red without the alpha limit (T064 records it).
3. **`evidence/compliance-statements.md` is new.** `compliance.md` is written by the workflow's report stage. The statements that FR-055, FR-060
   and R5 demand are therefore kept word for word in this file, and `compliance.md` must hold them. The source check reads this file always
   and `compliance.md` as soon as it exists.
4. **`Seraphis_PresentationTestWindow`** is an added small case: the never-shown window gives a real frame and running timers. Everything else
   rests on that, so it is proven before anything is built on it.
5. **The session is finished in the scaffold** (T024), because every red case needs it to be red for the right reason.
6. **SC-010's tooltip "on a tab of the strip"** (plan §7.2) is the tooltip of `drawer.tab_switch`: the seven tab elements have none (FR-016).

### Expected reds, by gate

| After | Red and expected | Anything else red |
|---|---|---|
| G4 | none | a defect |
| G5 | every case that T033 to T044 add (`[presentation]`, except `Seraphis_PresentationTestWindow` and `Seraphis_PresentationSessionIsolation`) | a defect, above all any case without `[presentation]` |
| G6 | the same set or a part of it; the provider is still a placeholder | a defect |
| G7 | `Seraphis_PresentationSchemaRevision` only: the listing does not exist yet | a defect |
| G8 to G10 | none | a defect |

A case is red **by an assertion**. A crash, a hang or a build error is a defect at every gate.

### Dependency overview

```
G1 T001 ─ start record, spec corrections
G2 [P] T002 profile · T003 lane helpers
G3 T010 ─ engine rule (independent of the C++ below)
G4 T020 src scaffold → T021 controller → T022 test scaffold → T023 roster → T024 session
G5 [P] T031 oracle · T032 conformance · T033..T044 red cases · T045..T049 lane scripts
G6 [P] T050..T056 modules
G7 T060 → T061 → T062 → T063 provider → T064 alpha limit
G8 T070 identifier review → T071 listing
G9 T080 source checks (red) → T081 documents (green)
G10 T090 CI → T091 lanes.md → T092 closing checks
main loop: commit, O13, A13, B13, W13, U13, B10, C10, B11, B12, C12, CI
```

### SC → task map

| SC | Red case | Implemented by | Proven by |
|---|---|---|---|
| SC-001, 002, 003, 005 | T034 | T050, T052, T056, T060 | NATIVE |
| SC-004 | T034 | T050, T060, T071 | NATIVE |
| SC-006, 007 | T035 | T051, T060 | NATIVE |
| SC-008, 009, 010 | T036 | T055, T061, T063 | NATIVE |
| SC-011 (and SC-043 (1)) | T037 | T055, T061 | NATIVE |
| SC-012 to SC-015 | T038 | T052, T053, T055, T062 | NATIVE |
| SC-016, 017 | T033 | T054, T063 | NATIVE |
| SC-018 | T039 | T021, T055, T056, T063 | NATIVE, A13 (nested case) |
| SC-019 | T040 | T053, T055, T062 | NATIVE |
| SC-020 to SC-022, SC-025 | T041 | T020 (view state), T051, T060 to T063 | NATIVE |
| SC-023 | T039 | T063 | NATIVE |
| SC-024 (and SC-043 (2)) | T040 | T053, T054, T064 | NATIVE |
| SC-026, 028 | T042 | T056, T063 | NATIVE; SC-028 also lane A13 (T045) |
| SC-027 | T043 | T055, T056, T063 | NATIVE |
| SC-029 | T047 (rules) | all of G6, G7 | lane W13 |
| SC-030, 031 | T044 | T060 to T063 | NATIVE |
| SC-032, 033 | T049 (rules), T023 | T020 to T023 | lane O13; again `ci.yml` |
| SC-034 | T080 | every task (rule 1) | T092, T080's scope rule |
| SC-035 | T049 (rules) | every task | lane O13 (warnings); closing gate and T092 (tidy) |
| SC-036 | T046 (rules) | T020 | lane B13 |
| SC-037 | T048 (rules) | T020, T021 | lane U13 |
| SC-038 | none possible | T090 | PENDING-CI |
| SC-039 | T024 | T024 | NATIVE |
| SC-040 | T080 | T080, T081 | EV |
| SC-041 | T010 | T010 | ORCH |
| SC-042 | none | T010 | lanes B10, C10, B11, B12, C12 |
| SC-043 | T037, T040 | T055, T064 | NATIVE |

**FR → task:** the spec's SC rows and plan §7.2 name the FRs that each case proves, and all 65 are named there or here. A task's "Proves" line
names only the FRs its own code decides.
**FRs without a case of their own:** FR-001 to FR-003, FR-005, FR-006: SC-034, SC-036, SC-037, SC-040. FR-018 (the revision rule), FR-019, FR-054 to
FR-057, FR-060 to FR-062: SC-040 (T080, T081). FR-058: SC-038 (T090). FR-059: SC-040 (T032, T080). FR-065: SC-042 (T091).

---

## G1 — Start (sequential)

### T001 — Start record and spec corrections

**Files:** new `evidence/records/start.md`; edit `specs/krate-demo-phase13/spec.md`.

1. `git status --porcelain`. **STOP AND SURFACE** when `plugins/`, `apps/krate-demo/`, `tools/` or `.github/` holds an uncommitted change.
2. Write `start.md`: a line `## Phase base: <40-hex HEAD>` (T003 parses this form); the untracked and changed files as found (the scope check
   subtracts them); FFmpeg, CMake and Node versions; the values of `KRATE_PRESENTATION_API`, `VSTWORK_COPY_TO_VST3_FOLDER` and
   `VSTWORK_INSTALL_PRESETS` in `build/krate-demo-probes`, `build/windows-x64-release`, `build/windows-ninja` and `build-asan`, read from
   each `CMakeCache.txt`. A tree that differs from plan §8.2 is reported, not changed.
3. ODR search over `dsp/`, `plugins/`, `tests/` for every class and struct name of plan §3 and §7.1. Accepted hits, listed with file and line:
   the same names in namespace `Profundum` and in the fixture (other namespaces or binaries); `BoundView` in an unnamed namespace of
   `tests/unit/parameter_surface_test.cpp`, the same binary, which stays unambiguous as long as no test writes
   `using namespace Seraphis::UI`. **STOP AND SURFACE** on any other hit in namespace `Seraphis`, `Seraphis::UI` or `SeraphisTest`.
4. Correct the spec by the five rows of the first table in plan §0, with the values of its column "Used here": the A13 build (Release with
   `/Zi`), SC-034's scope rule (PD13), FR-026 (a collapse hides a tooltip only when its element will no longer show), FR-032 (`open` shows the
   hidden browser again; no browser is removed), SC-029 (the 300 ms pause, and that SC-008 alone proves the order). No other sentence of the
   spec changes and no threshold moves.

**Verify:** `git diff --stat` names only `spec.md` and the new record. **Gate:** none (`specs/` only).

---

## G2 — Run helpers [P]

### T002 [P] — `test-profile.mjs`

**Files:** new `evidence/test-profile.mjs`, `evidence/test-profile.test.mjs`. **Proves:** FR-053's second half.

**Test first.** (1) `makeProfile` creates a new folder below its root with `APPDATA`, `LOCALAPPDATA` and `USERPROFILE` inside it, and
`Krate Audio/Seraphis/update_state.json` holds a `last_check_epoch` within 5 s of now. (2) `seedUnchanged` is true for an untouched seed and
false after one byte changed. (3) `main` with a child that exits 0 returns 0, with one that exits 3 returns 3. (4) A child that rewrites the seed
makes the run fail, and the last line starts with `GATE RED settings:`. (5) `removeProfile` deletes only the folder it was given and refuses a
path outside the root.

**Implement** Phase 11's wrapper (`specs/krate-demo-phase11/evidence/test-profile.mjs`) with the plugin `Seraphis` and the root
`F:/tmp/krate-demo-phase13`, and the same exports `makeProfile`, `seedUnchanged`, `removeProfile`, `runWithProfile`, `main`. The seed comes from
`seedUpdateState(appData, 'Seraphis', now)` (`apps/krate-demo/probes/driver/launch-env.mjs:102`). It is a file of its own, because the plugin name is a
constant in Phase 11's.

**Gate:** EV.

### T003 [P] — `lane-common.mjs`

**Files:** new `evidence/lane-common.mjs`, `evidence/lane-common.test.mjs`.

**Test first.** `phaseBase(text)` returns the SHA of `## Phase base: <40-hex>` and throws on a short, missing or second one.
`requireLaneRecord(name, head, readJson)` returns the record when `passed` is true and its HEAD equals `head`; it throws, naming the lane to run
first, for a missing record, `passed: false` and another HEAD.

**Implement:** `RECORDS_DIR = 'specs/krate-demo-phase13/evidence/records'`, the two functions, and re-exports of `busyMachine`, `requireTool`,
`sha256File`, `writeJson`, `headCommit`, `listing`, `compareListings`, `checkInstallsOff`, `PHASE_TREE`, `REPO_ROOT` from Phase 11's `lane-common.mjs`.

**Gate:** EV.

---

## G3 — The recording engine (sequential)

### T010 — A hidden highlight that goes is no visible change (FR-063)

**Files:** `apps/krate-demo/tests/unit/engine-presentation-tracker.test.ts`, `apps/krate-demo/tests/unit/engine-presentation-visible-changes.test.ts`,
`apps/krate-demo/src/engine/presentation-tracker.ts`; new `evidence/records/sc-041-red.md`. **Proves:** SC-041.

**Failing tests first.** Add a tab below the collapsed panel and a control below that tab to the schema of the tracker test. Cases:
- With the panel at `expanded: false`, an operation's event that only removes the highlight of a control inside the panel does **not** make
  `changedVisibly` true: once for a direct child, once two levels below, once when the change arrives through `resync`.
- Each of these still counts: the same removal with the panel expanded; the removal of the panel's own highlight; the removal outside any
  panel; adding a highlight in the collapsed panel; an operation that removes a hidden highlight and also changes `open` or `selected`; a
  reset that first removes highlights in the expanded panel and then collapses it.
- In the visible-changes test, through the engine: `clear_all_highlights` and `reset_presentation_state` with only a hidden highlight give no
  `visibleChanges` entry; the counter-cases give one.

Run `npx vitest run tests/unit/engine-presentation-tracker.test.ts tests/unit/engine-presentation-visible-changes.test.ts` on the unchanged
engine. Copy the failing case names and assertion lines into `sc-041-red.md`. The counter-cases are green before and after.

**Implement** `onlyHiddenHighlightRemoved` exactly as in plan §3.11: keep the constructor's index, lift `COMPARED` out of `resync`, use the
function in `onEvents` (with the map from before the event) and in `resync` (with the map from before the resync). No other file under `src/`
changes.

**Gate:** ORCH. Expected reds: none.

---

## G4 — Scaffold (sequential)

### T020 — Every source header, frozen, with placeholder bodies

**Files:** `CMakeLists.txt`; new `src/controller/presentation_{schema,operations,provider,service,test_seams}.{h,cpp}`,
`src/controller/presentation_parameter_texts.h`, `src/controller/presentation_view_state.h`,
`src/ui/presentation_{menus,bindings,overlays,editor}.{h,cpp}`.

- Headers exactly as the blocks of plan §3.2 to §3.10. After `#pragma once` the first directive is `#if KRATE_PRESENTATION_API` and its `#endif` is
  the last line of code. Bases: the two overlay views derive from `VSTGUI::CView`, `PresentationMenus` from
  `VSTGUI::OptionMenuListenerAdapter`, nothing else in `src/ui/presentation_*` has a base.
- **Frozen private names** that the test access reads: `PresentationService::seams_`, `provider_`, `editor_`, `served_`, `tickCount_`
  (`std::uint64_t`, raised once per finished tick on the UI thread); `PresentationProvider::raiseSchemaGeneration()`;
  `UI::PresentationEditor::rebind(std::span<const PresentationRow>)` and `menus_`; `UI::PresentationMenus::storedSession_`. The controller's member
  is `presentation_` (T021).
- **Placeholder bodies**, each file with a comment `PLACEHOLDER(T05x)` or `PLACEHOLDER(T06x)` naming its owner. No throw, no crash, no false
  success: `presentationRows()` is empty; `invoke` returns `kNotInitialized`; `setReceiver` returns `kResultFalse`; the provider's
  operations answer `action_execution_failed`; `bind` binds nothing; `setDrawerOpen` returns false and moves nothing; `openPopup` returns false;
  `presetBrowserOpening` returns false; the life-cycle functions do nothing.
- **Complete here:** `presentation_view_state.h`, whose three functions are `inline` (plan §3.3, FR-020, FR-021). `elementVisible` asks only for
  the selected tabs above the element and never reads `expanded`; `select` on a tab is always available; `elementState` carries `expanded` on the
  panel, `selected` on a tab, `open` on a popup, `tooltipVisible` on a tooltip, and `highlighted` only when set. No `selectedTab`. T036, T038
  and T041 hold its cases.
- The `static_assert`s on the three counts of plan §3.2 come with T050, not here.
- CMake: the ON block of plan §8.1 between `krate_plugin_core(...)` and `smtg_add_vst3plugin`, listing every file above, linking
  `krate_presentation_vst3` PUBLIC.

**Test:** none of its own. One existing case goes red by design: `Seraphis_Phase11_ViewSurface_IsExactlyThreePlusSubController` now counts five
view classes instead of three. Run it once by name and keep the failing line for T023.
**Verify:** one configure and one capped build, zero warnings; `node tools/lint-odr.js` and `node tools/lint-presentation-api-guard.js` exit 0.

### T021 — Controller wiring

**Files:** `src/controller/controller.{h,cpp}`. **Proves:** FR-007 (the interface), FR-049 to FR-052 (the hooks), FR-032 (the browser functions).

Plan §3.1 in full: the guarded base class, constructor, out-of-line destructor, the two transport methods forwarding to the service,
`openPresetBrowserIn`, `forgetPresetBrowser`, the `friend`, `presentation_`, `DEF_INTERFACE`, and the five hooks at the stated position:
`start` last in `initialize`, `stop` first in `terminate`, `editorOpened` last in `didOpen`, `editorClosing` first in `willClose`,
`presetBrowserOpening` in `togglePresetBrowser` before a browser is created. `openPresetBrowserIn` opens `hidden` after `onCategoryTabChanged(-1)`, or repeats
the four construction lines of `togglePresetBrowser`; those are not factored out, because the OFF text must stay the phase base's.

**Failing test first:** none can compile before the interface exists; `Seraphis_PresentationTestWindow` (T024) asserts that `queryInterface`
gives the transport, and T034 to T043 test the rest. **Verify:** one build; the existing `[ui]`, `[lifecycle]` and `[controller]` cases green through
`run-gate.js`, `Seraphis_MultiEditor_RefcountGatesCorrectly` and `Seraphis_DrawerTab_ClickOpensACollapsedDrawer` named in the notes.

### T022 — Every test support header, a placeholder per test file

**Files:** `tests/CMakeLists.txt`; new in `tests/unit/presentation/`: `presentation_test_window.{h,cpp}`, `presentation_session.{h,cpp}`,
`presentation_test_access.{h,cpp}`, `presentation_oracle.{h,cpp}`, `presentation_conformance_checks.{h,cpp}`, and
`presentation_{schema,errors,panel,tabs,highlight,menus,popup,tooltip,state,lifecycle,two_editors,threads}_test.cpp` (comment only).

Freeze the headers of plan §7.1, namespace `SeraphisTest`. A support function that is not written yet ends in a Catch2
`FAIL("PLACEHOLDER(T0xx)")`.
- **Window:** the never-shown parent (no `WS_VISIBLE`, never `ShowWindow`, outside the desktop), `pumpUntil(predicate, 10 s)`, and the static
  initialiser `CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)`, never undone. Complete in this task. Not wrapped for unity.
- **Session:** options `{SessionEditor::Real | Headless | None, startController}`; `openEditor`, `closeEditor(which)`, `openSecondEditor`, `frame(which)`,
  `editor(which)`, `controller()`, `reinitialize`, `terminateController`, `drain()`, `setZoom(int percent)`, `setContentScale(float)`, `transport()`,
  `call(operationName, json)`, one typed helper per contract operation, `takeEvents()` (raw documents), `endedOperations()`, `setClock`,
  `advanceClock`, `edits()`, `clearEdits()`, `redirectedFolder()`; the pure `compareSettings(seedBefore, folder)`, empty when nothing changed. Seraphis has
  no recording component handler, headless editor or in-memory zoom store of its own, so the session defines them in its `.cpp`.
- **Access:** one static function per row: seams, tick count, `raiseSchemaGeneration`, `rebind`, the stored menu session.
- **Oracle:** `expectedRect(session, id)`, `expectedShownPart(session, id)`, `overlayRects(frame)`, `overlayCount(frame)`, `tooltipView(frame)`,
  `browserCount(frame)`, `readViews(session)`, `userPressHandle`, `userPressTab`, `userOpenMenu`, `userPickRow`, `userDismissMenu`,
  `userPressPresets`, `renderFrame`, `pixelAt`; the list of all rows with identifier, view and place, written by hand from
  `editor.uidesc` and Appendix A and never read from the row table.
- **Conformance:** `ConformanceHooks`, the six checks of P11 §7.1 and `checkPanel(const ConformanceHooks&)`. Header and `.cpp` include no
  Seraphis header (FR-059).
- CMake: plan §8.1's ON block between `catch_discover_tests` and `krate_test_pch`, with all files, `nlohmann_json::nlohmann_json` and
  `SERAPHIS_TEST_DATA_DIR`.

**Verify:** one build, zero warnings; `node tools/wrap-test-unity.js --check plugins` green.

### T023 — The roster is amended

**Files:** `tests/unit/controller/custom_view_test.cpp` (the roster case and its helpers only); new `evidence/records/fr-057-red.md`.
**Proves:** FR-057's test half.

The red run exists already: T020's failing line (five view classes instead of three) goes into `fr-057-red.md`.
**Implement** plan §7.3, "The roster test": arms 1 and 2 keep every assertion, and arm 2 leaves out headers whose name starts with
`presentation_`. New section "arm 3" over exactly those headers with the same parser: exactly two clauses with the base `VSTGUI::CView`,
`PresentationHighlightView` and `PresentationTooltipView`; every other base is `VSTGUI::OptionMenuListenerAdapter`; the first directive after
`#pragma once` is `#if KRATE_PRESENTATION_API`, its `#endif` is the last code line, nothing stands outside. The scan must find at least four
headers. Three seeded corpora must fail: a third view class, another base, a line outside the guard. The allowlist of arm 2 does not grow.

**Verify:** one build; the roster case green; `git diff` shows no change outside the case and its helpers.

### T024 — The session, the window case and the isolation case

**Files:** `tests/unit/presentation/presentation_session.cpp`, `presentation_test_access.cpp`, `presentation_lifecycle_test.cpp` (two cases).
**Proves:** SC-039, FR-053's first half, correction 4.

**Failing tests first:**
- `Seraphis_PresentationTestWindow` `[seraphis][presentation]`: a real editor in the window has a platform frame and a size of 1000 × 700; a
  `CVSTGUITimer` started in the case fires within `pumpUntil`; the controller answers `queryInterface` for `IPresentationTransport`; the window
  is not visible.
- `Seraphis_PresentationSessionIsolation`: `compareSettings` is empty for an unchanged folder and names the fault for a changed seed and for an
  extra file. A session that opens and closes a real editor leaves the seed byte-equal and no other file in the redirected folder.

**Implement** the session (plan §6 item 2, §7.1): redirect with `ScopedSettingsDirRedirect`; seed `Krate Audio/Seraphis/update_state.json` with
`last_check_epoch` = now before `initialize`; `replacePresetManagerForTest` with temporary folders, again after `reinitialize`; the zoom in memory;
requests through the real transport and codec; a receiver that keeps every raw event; `onOperationEnded` installed before `initialize`, writing
under a lock of its own; `drain()` pumps until `tickCount_` has risen and requires it within 10 s. The destructor closes every editor that is
still open, releases the controller, then reports `compareSettings` with `CHECK`; it never throws.

**STOP AND SURFACE** when the window gives no platform frame or no timer tick, with the VSTGUI line where source and observation part. No shown
window and no simulated input as a way out.

**Gate:** NATIVE. Expected reds: none.

---

## G5 — Red cases, test support, lane scripts [P]

**Common to T033 to T044.** Write the cases of plan §7.2's row with every assertion of the spec's SC row and of its Phase 11 counterpart. The lines
below give the numbers that decide it. Requests go through the session. Expected values come from the oracle or the spec, never from the code
under test. Helpers have names of their own file, because unity builds join files. Wrap the file. A case above 15 s in its first run is split by a
suffix. **No build in this group. Gate:** NATIVE, which compiles the group; all these cases are expected red.

**Common to T045 to T049.** Test the pure rules first (`lane-*.test.mjs`), then write the script from plan §10. A lane refuses on a busy machine,
writes `records/lane-<id>/result.json` with HEAD, phase base, steps, hashes, `passed` and `lastLine`, builds with `-- -m:2 /nr:false`, and starts
Seraphis only behind T002's profile. It may import `cappedBuild`, `runLogged`, `warningCheck`, `bundleCheck` and the cache readers of Phase 11's
`lane-b11-build.mjs`, never its `runProfiled` or `pluginvalRun`. The task returns "deferred to the main loop at close: run `<script>`". **Gate:** EV.

### T031 [P] — Oracle

**Files:** `presentation_oracle.cpp`.

Everything is computed from the live views and the frame's children. Rectangles: the sum of the origins from the frame's child down to the view. A
tab is the strip's width divided by its seven segments. The shown part follows the spec's words (DS9) in the oracle's own code: inside the
drawer cut to the drawer, outside it cut at the drawer's top. `readViews`: page from the visible page container, `expanded` from the drawer's
rectangle, `open` from the modal view and from a browser with `isOpen()`, tooltip and highlights from the overlay views. User-side changes are
direct calls on live views. Offscreen rendering as `tests/test_helpers/editor_screenshot.h` does it.

### T032 [P] — Conformance checks

**Files:** `presentation_conformance_checks.cpp`. **Proves:** FR-059; the common halves of SC-001, 006, 007, 008, 020, 026.

The six checks of P11 §7.1 (`checkDiscovery`, `checkStateEqualsViews`, `checkEventRules`, `checkErrors`, `checkBounds`, `checkLifecycle`), using only the
hooks and the contract headers, with the full bounds table of P11 SC-032 and the seven precedence pairs each with its control request.
New: `checkPanel`. It finds every panel in the schema and proves for each: `expand` and `collapse` send the state event before the terminal event;
`expanded` in the state at that moment is the new value; a repeated request succeeds without a state event; `visible` of the panel's children is
the same before and after. It fails when the schema holds no panel.

### T033 [P] — Menus: SC-016, SC-017

**Files:** `presentation_menus_test.cpp`.

- `Seraphis_PresentationOptionMenus`, 14 menus: `pending` and no terminal event before the menu is fully drawn; then `completed` and `open: true`;
  inside the frame at zoom 100 and 200 with content scale 1 and 2; the view is gone when `close` completes; a second menu, and the browser,
  close the first and report it first; 0 edits; a stale session identifier (test access) gives `failed`, `popup_not_closed`, state still
  `open: true`.
- `Seraphis_PresentationMenuPicks`, 14 menus × opened by the API and by the user: a pick (`CDataBrowser` row, then Return through
  `CFrame::dispatchEvent`) gives exactly one `beginEdit`, `performEdit`, `endEdit` with the row's value; a dismissal before fully drawn gives
  `failed`, `closed_by_user`, 0 edits. A pick followed without a pump by each of six followers (API `close`, a page change, a collapse, a reset,
  the editor closing, `terminate`) reaches the host exactly once.

### T034 [P] — Schema: SC-001 to SC-005

**Files:** `presentation_schema_test.cpp`.

- `Seraphis_PresentationDiscovery`: `checkDiscovery`; the nine capabilities of FR-009 exactly, no `scroll_to_element`, plugin `seraphis`,
  `[demo_focus]`, maximum 8; equal with and without an editor.
- `Seraphis_PresentationSchemaMatchesEditor`: 245 elements, 1 / 7 / 96 / 15 / 9 / 117 by type; both directions over the live tree; the only
  custom views without an element are the version label and the update banner. Seeded through `rebind`: a wrong key leaves exactly that row unbound
  and an action on it fails with `view_not_bound`; a table without one row fails the reverse check.
- `Seraphis_PresentationRelatedParameters`: the 107 IDs of Appendix A (a literal list in the test) are exactly the related parameters, each belongs
  to the VST ID its view is bound to, and they are all parameters the controller registers; each label equals `getParameterInfo`'s title; no
  element ID equals a parameter ID; a seeded one-character difference fails.
- `Seraphis_PresentationSchemaRevision`: the schema equals `presentation-schema.r1.txt`; two calls are equal; both guards give
  `schema_revision_mismatch` with both values; the listing files are exactly `r1` to `r<schemaRevision>`, with a seeded missing and a seeded surplus
  file. Red until T071.
- `Seraphis_PresentationSchemaListingWrite` `[.][presentation-listing]`: writes the listing in Profundum's block format to the path in
  `SERAPHIS_PRESENTATION_LISTING_OUT`; fails without it. It never writes into the source tree.
- `Seraphis_PresentationElementText`: lengths and `isValidElementId`; the search rules with a seeded hit each and only `Polyphony` and `Seed`
  exempt; tab labels from the live strip, handle and EDIT toggle labels from the live titles; the fixed labels of FR-017; tooltip pattern;
  the "collapse the drawer first" sentence on exactly the set of six computed from live rectangles; the constellation's and the drawer's extra
  text; a seeded missing sentence.

### T035 [P] — Errors: SC-006, SC-007

**Files:** `presentation_errors_test.cpp`.

`Seraphis_PresentationErrors`: `checkErrors`; `scroll_to` on one element of each type, `expand` on one of each type but the panel, `open` and `close` on
`drawer` give `unsupported_action`; an action on an unselected page's element gives `element_unavailable`, and `select` on every tab stays
available; ten codes are listed with the case that produces each; the state is equal after every failure.
`Seraphis_PresentationBounds`: `checkBounds` with Seraphis' tag numbers and class names as forbidden text in every document.

### T036 [P] — The panel: SC-008, SC-009, SC-010

**Files:** `presentation_panel_test.cpp`. **This is the reason for the phase.**

- `Seraphis_PresentationPanel`: `checkPanel`; expand then collapse on each of the seven pages; **inside the event receiver**, when
  `action_completed` arrives, `getViewSize()` equals `kOpenRect` or `kCollapsedRect` exactly, `expanded` equals `isOpen()`, and a state query
  answers the new value; repeats send no state event; the handle's value is 1 when open and 0 when collapsed after every API change. With
  `holdDrawer`: `expand` and `collapse` each `failed`, `panel_not_moved`, the state is the drawer's real one and the handle's value agrees with it. A
  tab press that opens the drawer, a handle press that collapses it, then a reset: no state event, and the handle's value is 0.
- `Seraphis_PresentationPanelByUser`: value and `valueChanged()` on the live handle and strip; one drain; exact events without `operationId`; a tab
  press on the collapsed drawer reports `selected` and `expanded`.
- `Seraphis_PresentationPanelSideEffects`: collapse with each of the 12 drawer menus, with a drawer tooltip, with 8 highlights: popup or
  tooltip, then `expanded`, then the terminal event, all with the `operationId`; the 8 highlights stay in the state and none is drawn. A
  tooltip on `drawer.handle` and one on `drawer.tab_switch` stay after a collapse by the API and by the user; a header menu and the browser
  stay open. Expand with a tooltip on each of the six covered elements: it hides first. Tooltip and highlights again with a user's collapse,
  without `operationId`. A mouse-down through `CFrame::dispatchEvent` on the handle while each drawer menu is open: one `open: false`
  without `operationId`, 0 edits, the drawer stays open.

### T037 [P] — Pages: SC-011, SC-043 (1)

**Files:** `presentation_tabs_test.cpp`.

`Seraphis_PresentationTabSelection`: 42 changes × 2 drawer positions; page container, strip value and state agree; the drawer's rectangle is the same
before and after each of the 84. On the five pages with a menu, drawer open: menu, tooltip and highlight set, then left once by `select` and once by the
user; the exact event list popup, tooltip, highlight, tab change, all with the `operationId` before the terminal event, or all without one.
One offscreen render of the strip per target page: the accent colour stands in the new segment and not in the old one.

### T038 [P] — Highlights: SC-012 to SC-015

**Files:** `presentation_highlight_test.cpp`.

- `Seraphis_PresentationHighlightRects`: 128 elements in groups of 8, 2 drawer positions, 5 zoom steps × content scale 1, 1.25, 2; 0.01 design
  units and 0.05 pixels; the constellation 1000 × 638 collapsed and 1000 × 388 open; the overlays follow zoom, scale and drawer without a new
  request; the hit test at the centre is the same with and without.
- `Seraphis_PresentationNotShown`: exactly 99 refused while collapsed and exactly 6 while open, as sets computed by the oracle; `open` and
  `show_tooltip` refused in the same way; `visible` and `available` by the contract's rule; hidden, kept in the state, drawn again; the
  no-op rules on an undrawn highlight, `durationMs` restarting the expiry on the test clock, a changed persistence refused; removal by
  `clear_highlight`, `clear_all_highlights` and a reset sends one state event with the `operationId`; equal renders around `clear_highlight`.
- `Seraphis_PresentationHighlightLifecycle`: persistent, timed, 8 at once, the ninth refused also when some are undrawn, replaced, cleared; 0
  overlay views in the frame after each clear.
- `Seraphis_PresentationHighlightPixels`: one element of each of five types plus the constellation with the drawer open; P11 SC-033's rules:
  only the outline changes, `#40E0FF` within 8 of 255, nothing inside an open browser's panel, no pixel of the drawer. No digest.

### T039 [P] — Browser and pending opens: SC-018, SC-023

**Files:** `presentation_popup_test.cpp`.

- `Seraphis_PresentationPresetBrowser`: API and own button; after the own close one API `open` opens it; exactly one browser in the frame after
  every step; a highlight and a tooltip lie below it, also one added while it was hidden; the Presets button opens with one press after an API
  close; the preset folders hold the same files afterwards.
- `Seraphis_PresentationPresetBrowserNested`, also `[lifecycle]`: a test view inside the open browser gets a mouse-down through
  `CFrame::dispatchEvent`; its handler sends `close`, `open` and a reset and pumps until all three have completed, then returns. The test view was not
  destroyed meanwhile, the browser is the same child of the frame, closed, and `onSearchTextChanged("")` on it works.
- `Seraphis_PresentationPendingOpen`: six followers (`close`, another menu, the browser, `select`, `collapse`, reset), each through
  `perform_presentation_action` and through `set_presentation_state` on either side: `cancelled`, `superseded`, one terminal event. An invalid later
  request leaves the open pending and it completes. Timeout and cancel for both operations: the state event of the close with the `operationId`,
  then one terminal event. No menu view left, 0 edits.

### T040 [P] — Tooltips and look: SC-019, SC-024, SC-043 (2)

**Files:** `presentation_tooltip_test.cpp`.

- `Seraphis_PresentationTooltips`, split by scale from the start (`_Scale100`, `_Scale125`, `_Scale200`, `_DrawingOrder`): 117 texts equal the parsed
  `resources/editor.uidesc`, in a drawer position in which the element shows, at five zoom steps; below or above, left edges aligned, width at most 320,
  inside `frameDesignRect`, never over its element; at most one; above highlights, below a menu and the browser; it follows the drawer. A hover
  event passes over the strip and the slot selector first.
- `Seraphis_PresentationLook`: each colour field of the menu theme is `panel`, `text` or `accent` as parsed from the editor description, with the
  background's red, green and blue equal to `panel` and its alpha 254; the font is `label-font`; offscreen renders of an open menu and of a tooltip
  over a bright area show those colours within 8 of 255 and nothing through.

### T041 [P] — State: SC-020, SC-021, SC-022, SC-025

**Files:** `presentation_state_test.cpp`.

- `Seraphis_PresentationStateAndEvents`: a script of host requests and user-side changes; after each step the state equals `readViews`; the event
  list equals the expected one; one terminal event per operation; no raw document holds `selectedTab`.
- `Seraphis_PresentationResetAndRestore`: 56 start states (14 × nothing, 8 highlights and a tooltip, browser, menu); `kCollapsedRect` at the terminal
  event; the default state gives no state event; a reset while an `open` is pending ends both operations with one terminal event each and
  leaves no menu; 14 round trips in the same editor and in a new one.
- `Seraphis_PresentationSetState`: one section per bullet of SC-022, every `result` compared.
- `Seraphis_PresentationOperations`: timeout, cancel, the 257th open operation, 256 kept records, identifiers that rise across two editors and
  across `terminate` and `initialize`.
- `Seraphis_PresentationSchemaChanged`: exactly one `schema_changed` when the test raises the generation; an older guard then fails.

### T042 [P] — Lifecycle: SC-026, SC-028

**Files:** `presentation_lifecycle_test.cpp` (adds to T024's two cases). Tags also `[lifecycle]`.

- `Seraphis_PresentationLifecycle`: `checkLifecycle`; before the first editor, with one, after closing, after reopening, after both `terminate` paths;
  an unfinished operation becomes `cancelled`, `editor_closed`, without a terminal event and is seen once by `onOperationEnded`; the reopened
  editor is in the default state; a menu open at close sends 0 edits; headless `open` gives `popup_not_shown`. `terminate` with drawer,
  menu, highlight, tooltip and operation open: 0 later events, no overlay and no menu listener left, `willClose` afterwards is safe. One section
  with the zoom menu and one with a menu shown as the SDK shows its right-click menu, open while the API opens and closes a menu and
  while the editor closes (PD6).
- `Seraphis_PresentationDestroyDuringRequests`: 200 rounds of open and close with the drawer moving while a second thread sends requests, every
  one answered; 0 events after `terminate`; the reference count is back at its start. 50 rounds in which the test's response stream holds one
  call inside the adapter: `terminate` returns only after it, and later calls return a transport failure. The reference count is compared inside
  the same run, never with a constant from another machine.

### T043 [P] — Two editors: SC-027

**Files:** `presentation_two_editors_test.cpp`. Tags also `[lifecycle]`.

`Seraphis_PresentationTwoEditors`: each bullet of SC-027 as a section, on two real frames, with the views of both compared: the second is
served; the first one's handle moves the second one's drawer, reported without `operationId`; the first closes while the second has
`page.body`, a highlight, a tooltip and the browser open, and only the browser is reported closed, once; then seven operations complete and the
views agree after each; never more than one browser. The same with a menu, which stays open. The second closes first: no editor, a knob of the
first still gives one edit triple, a third editor is served.

### T044 [P] — Audio and threads: SC-030, SC-031

**Files:** `presentation_threads_test.cpp`.

- `Seraphis_PresentationChangesNoParameter`: every action of every element in both drawer positions, one refused action per unsupported kind; all
  normalized values, the component state bytes and `editMessageSendCountForTest()` are unchanged; 0 edits. All refusals are collected and
  reported together.
- `Seraphis_PresentationThreads`: 1,000 operations from a second thread while a third runs `process()` with notes and automation; all complete; 0
  view changes off the UI thread, 0 presentation locks on the audio thread, each counter with a seeded negative; 20 automated
  parameters show in their views; at least 20 cloud frames with rising `sequence` during the run and one after it, each current after one tick
  of the constellation's timer and followed by a redraw request (`invalidCountForTest`). Notes are released before the render loop stops.

### T045 [P] — Lane A13

**Files:** new `evidence/lane-a13-asan.mjs`, `evidence/lane-a13-asan.test.mjs`. **Proves (when run):** SC-028's second half.

Plan §10 row A13; model `specs/krate-demo-phase11/evidence/asan-lifecycle.mjs`, whose `missingCacheLines`, `releaseHasDebugInfo` and `judgeAsan`
may be imported. Configure `build-asan` with VS 2022, ASan ON, the option ON, installs OFF; **Release with `/Zi`** (PD10), never RelWithDebInfo;
the directory of the tree's `cl.exe` first on PATH for build and runs; the listed cases of `[presentation][lifecycle]`, then `run-gate.js`
with `--base <phase base> --share 4`. Tests: a report in a shard log fails; a run with fewer cases than listed fails; a missing required
case fails (`Seraphis_PresentationLifecycle`, `Seraphis_PresentationDestroyDuringRequests`, `Seraphis_PresentationTwoEditors`,
`Seraphis_PresentationPresetBrowserNested`); a cache with an install switch ON fails.

### T046 [P] — Lane B13

**Files:** new `evidence/lane-b13-build.mjs`, `evidence/lane-b13-build.test.mjs`. **Proves (when run):** SC-036.

Plan §10 row B13: committed sources; option ON and both installs OFF in `build/krate-demo-probes`; capped build of `Seraphis` and
`krate_demo_host`; `check-presentation-absent.js` must exit **1**; pluginval strictness 5 on the bundle by path behind the profile; SHA-256 of bundle and
host; the system VST3 folder's listing equal before and after (read only). Tests: each verdict on planted step results, among them exit 0 of the
bundle check (a failure here), a changed listing and a non-zero pluginval exit code.

### T047 [P] — Lane W13

**Files:** new `evidence/lane-w13-window.mjs`, `evidence/lane-w13-window.test.mjs`. **Proves (when run):** SC-029.

Plan §10, "W13", steps 1 to 7; models `specs/krate-demo-phase5/evidence/lane-w5-window.mjs` (session, seeds, desktop check) and Phase 11's
`lane-w11-window.mjs` (`captureCommand`, `judgementMarkdown`). Two sessions, zoom 100 and 150, through `openHostSession` with the build-tree bundle; never the
Phase 1 spike (PD14). `FRAMES` has the 19 entries of SC-029 in that order; the next request, a state query included, goes out only after the
capture of the step before. 300 ms pause before each capture. The script plays no note and ends with `shutdown()` in every path.
Requires B13's record for HEAD. `--judge` reads `judgement.md` and passes only when all 38 answers are yes.
Tests: `FRAMES` has 19 unique slugs, frame 2 follows `expand`, frame 9 the explicit `collapse`, frame 19 the reset; the event rule fails on a
state event after the terminal event, on another `operationId` and on one without any; the state rule fails on a second selected page; the
client size rule (1000 × 700 times the zoom); the judgement parser fails on a missing, an unanswered and a "no" row.

### T048 [P] — Lane U13

**Files:** new `evidence/lane-u13-off.mjs`, `evidence/lane-u13-off.test.mjs`. **Proves (when run):** SC-037.

Plan §10, "U13", steps 1 to 7. It refuses without `--plugin-unloaded`, with a loaded Krate plugin, and with too little free space on the work
drive. The base checkout is a clone in `F:/tmp/krate-demo-phase13/base` with a configuration of its own, never a linked worktree. **The script
never runs `git config`, `git submodule` or `git worktree` in the repository itself**, and it compares the repository's `.git/config` byte for
byte before and after. The clone is configured OFF, installs OFF, with `FETCHCONTENT_SOURCE_DIR_*` pointing at the existing sources, so
nothing is downloaded. Then the builds, the bundle check (exit **0** on the OFF bundle), pluginval, and the four renders base, OFF, ON,
base without a build in between, each with `--out` and the profile.
Tests: the command-line rule; every `git config` or `git submodule` command in the planned list has the clone as its directory; two different
base renders give exit 2 and "repeat the run"; equal bases and one different pixel give exit 1; the delete step names only the base folder.

### T049 [P] — Lane O13: both trees

**Files:** new `evidence/off-tree.mjs`, `evidence/off-tree.test.mjs`. **Proves (when run):** SC-032, SC-033, SC-035's warnings.

Plan §7.3, "`evidence/off-tree.mjs`", steps 1 to 4; model `specs/krate-demo-phase11/evidence/lane-o11-off-tree.mjs`. For each tree
(`build/windows-x64-release` OFF, `build/krate-demo-probes` ON with installs OFF): remove the object folders of `seraphis_core` and `seraphis_tests` by full name;
one capped build of `seraphis_tests`; zero warnings and `controller.cpp` in the log; SC-032's filter through the profile with `--base <phase base>
--share 4`; `Seraphis_PresetStatePaths` and `Seraphis_ProcessAllocatesNothing` in the shard logs; the fingerprint case by name; then
`compare-block-rate-fingerprints.js <off.csv> <on.csv>` exits 0. The target list never holds `Seraphis`.
Tests: a wrong switch is refused; a log without `controller.cpp` fails; a missing named case fails; a green gate with 0 cases fails; the object
folder rule refuses a path outside the two folders.

---

## G6 — Modules [P]

Each task replaces the placeholders of its own files behind T020's frozen headers. All code runs on the UI thread unless plan §2.3 says
otherwise. No build. **Gate:** NATIVE, which compiles the group; the presentation cases stay expected red until G7.

### T050 [P] — Schema and parameter texts

**Files:** `src/controller/presentation_schema.cpp`, `src/controller/presentation_parameter_texts.h`. **Proves:** FR-009, FR-011 to FR-017.

Plan §3.2: 128 rows in the stated order with key, parent, actions by type, text and `hasTooltip`; 107 parameter texts in Appendix A's order,
the semantic IDs word for word; the tooltip index built at compile time; `static_assert`s for 128, 117 and 245 (in the `.cpp`). Identifiers
come from Appendix A and FR-012 to FR-014 literally. Descriptions are written from the view's tooltip in `editor.uidesc` and from `MANUAL.md`, in
plain words. The covered sentence is one constant used by the six rows. No text holds a coordinate, size, tag, class or control-tag name.

### T051 [P] — Operations and seams

**Files:** `src/controller/presentation_operations.cpp`, `src/controller/presentation_test_seams.cpp`. **Proves:** FR-044, the counters of FR-047 and FR-048.

Plan §3.4 and §3.10, as in Profundum: one mutex, identifiers from 1 that go on across `terminate` and `initialize`, 256 not ended, the last 256
ended kept, a waiting terminal event sent also when its record is gone, `onOperationEnded` called once per ended operation outside the lock.
`setDrawerOpen` in T055 reads `holdDrawer`; nothing else in the product sets a seam.

### T052 [P] — Bindings

**Files:** `src/ui/presentation_bindings.cpp`. **Proves:** FR-034's rectangles, DS8, DS9, FR-051's binding rule.

Plan §3.8 and §2.5: one walk of the frame's tree with place and container chain; a `PresetBrowserView` is skipped; a row binds only when exactly one
view matches; the drawer comes from this frame, never from `controller.drawer_`. `liveRect` is read now, by adding the chain's corners.
`cutToShown` is pure and gives an empty rectangle for a width or height of 0 or less.

### T053 [P] — Overlay views

**Files:** `src/ui/presentation_overlays.cpp`. **Proves:** FR-034, FR-036, the tooltip half of FR-042.

Plan §3.9: `PresentationHighlightView` draws an opaque 2-unit `#40E0FF` outline inside its rectangle and nothing else. `layoutTooltip` is pure:
gap 2, padding 6, frame 1, text at most 320 units wide through `wrapDescriptionLines`, below the element or above it when there is no room, left
edges aligned, inside the area, never over the element. Colours `panel`, `text`, `accent`, font `label-font` from the editor
description. Both views are mouse-disabled.

### T054 [P] — Menus

**Files:** `src/ui/presentation_menus.cpp`. **Proves:** FR-031, FR-033 (menus), FR-042 (menus).

Plan §3.7, as in Profundum's `presentation_menus.cpp`: `popup` with a completion callback, the probe session for the identifier, `fullyDrawn`, a
wrong identifier gives `NotClosed`, a foreign modal view is neither reported nor closed. `makeMenuTheme` sets every colour field.
`installTheme` does nothing without a platform frame. **Leave out the alpha limit of 254** and mark the place with `PLACEHOLDER(T064)`.

### T055 [P] — The editor facade

**Files:** `src/ui/presentation_editor.cpp`. **Proves:** FR-020, FR-024, FR-025, FR-028, FR-029, FR-032, DS11, DS12.

Plan §3.9, all bullets. In particular:
- `setDrawerOpen(open)`: `DrawerContainer::setOpen` (not when `holdDrawer`), read back, handle value from what was **read** plus `invalid()`,
  `refresh()`, return whether the rectangle equals the constant. No mouse event, no processor message.
- `selectPage`: `setActiveTab`, the strip's value `page / 6`, `invalid()`; never opens the drawer.
- `refresh`: nine comparisons, old and new area invalidated, an empty shown part hides the overlay and keeps its record.
- Tooltip texts of all rows read once in the constructor (PD4).
- Insertion point looked up at every insert: a highlight before the tooltip, else before the browser, open or hidden, else before the modal view.
- **No line removes a preset browser from a frame** (PD8, R5). Close: `close()`, then `forgetPresetBrowser`. Open: `openPresetBrowserIn` with the
  hidden browser of this frame or `nullptr`.
- `rebind` for the tests binds the given rows anew.

### T056 [P] — The service

**Files:** `src/controller/presentation_service.cpp`. **Proves:** FR-007, FR-049 to FR-052.

Plan §3.6 and §2.2: `start` creates provider and adapter; `editorOpened` ignores `nullptr`, an editor without a frame and a call before `start`,
releases an editor that is still served, then creates facade, timer (10 ms) and `served_`; `editorClosing` acts only for `served_`, which it compares
and never dereferences; `presetBrowserOpening` closes an open menu, and opens a hidden browser of the served frame with one press; `stop` in the
stated order, adapter and provider destroyed under the exclusive lifetime lock; `invoke` checks before and after it takes the shared lock. `tickCount_` rises
at the end of each tick.

---

## G7 — The provider (sequential, one file)

All tasks edit `src/controller/presentation_provider.cpp` only, unless they say otherwise. One build and the named cases per task. The rule is plan §3.5
with §2.3, §2.4 and §2.6.

### T060 — Queries, admission, the tick

Discovery, schema, lifecycle status, state from the snapshot with the subset, `get_operation`, `cancel`, the contract's eight-step order, both
guards, all bounds, the queue, the three locks in their order, `snapshot_.editorOpen` changed with locks 2 and 3 both held, terminal events after the
state is published, the tick with its re-entry guard. An exception in a step ends that operation with `action_execution_failed`.

**Green after it:** `Seraphis_PresentationDiscovery`, `..SchemaMatchesEditor` (without the `view_not_bound` action), `..RelatedParameters`,
`..ElementText`, `..Bounds`.

### T061 — Drawer, pages, clean-up, `describe`

`changeViews` with the six checks in the order of PD7, `moveDrawer`, `selectPage`, `cleanUpFor`, `describe` in its six steps, outside changes in step 3
of the tick without an `operationId`. The state event always comes before the terminal event, and both only after the rectangle was read back.
`panel_not_moved` when it was not reached. The tooltip rule is `!isShownWith(row, open)` in both directions.

**Red before it, quoted in the notes:** `Seraphis_PresentationPanel`. **Green after it:** `..Panel` (without the reset arm), `..PanelByUser`,
`..TabSelection` for the arms without popup, tooltip and highlight.

### T062 — Highlights, tooltips, set-state, not shown, schema change

Capacity 8 before `element_not_shown`; the no-op rule before both; timed removal on the seam's clock; `clear_all_highlights`; `show_tooltip` and
`hide_tooltip`; `set_presentation_state` with all-or-nothing validation, then one change at a time, each judged at its turn;
`raiseSchemaGeneration` sends one `schema_changed`.

**Green after it:** `..HighlightRects`, `..NotShown` (without the arms on menus and reset), `..HighlightLifecycle`, `..Tooltips*`, `..SchemaChanged`,
the `view_not_bound` arm of `..SchemaMatchesEditor`.

### T063 — Popups, pending opens, reset, closing, shutdown

Menus and browser as one popup; `pending` until fully drawn; the reasons `popup_not_shown`, `closed_by_user`, `popup_not_closed`, `superseded`; timeout
and cancel close the menu first; reset with every view change of §2.6 and always `moveDrawer(false)`; `onEditorOpened`, `onEditorClosing` (records
`cancelled`, `editor_closed`, no terminal event), `shutdown`. Afterwards no `PLACEHOLDER(` is left under `src/` except T064's, and none under
`tests/unit/presentation/`.

**Green after it:** every `[presentation]` case except `Seraphis_PresentationSchemaRevision` and `Seraphis_PresentationLook`. A case that takes more than
15 s is split here by a suffix, all its assertions kept.

### T064 — The menu background: red first, then the limit (SC-043 (2))

**Files:** `src/ui/presentation_menus.cpp`; new `evidence/records/sc-043-red.md`.

1. Run `Seraphis_PresentationLook` by name without the limit. It must be red because the bright area shows through the menu. Copy the failing lines with
   the read pixel values into the record. If only the alpha field fails and the render does not, STOP AND SURFACE: plan §0 fault 2 is then wrong.
2. Limit the theme's background alpha to 254 in `installTheme`, with a comment that names `cviewcontainer.cpp:784`.
3. Run the case again: green.

**Gate:** NATIVE. Expected red: `Seraphis_PresentationSchemaRevision` only.

---

## G8 — Review and listing (sequential)

### T070 — Identifier review

**Files:** new `evidence/identifier-review.md`. **Proves:** FR-019. By an agent that did not write T050.

Write the listing with the hidden case (`SERAPHIS_PRESENTATION_LISTING_OUT` = a file in the task's own scratch folder). Review: one table with the 245
element identifiers, one with the 107 parameter IDs of Appendix A, and one row with a verdict and a reason for each of the eight checklist lines
of the contract (`presentation-api.md`, "Review checklist"). Also read every label and description against FR-017 and the manual. A finding is
corrected in `presentation_schema.cpp` or `presentation_parameter_texts.h` within the spec's identifiers, and the listing is written again. An
identifier of the spec that fails the checklist is STOP AND SURFACE.

### T071 — The committed listing

**Files:** new `tests/data/presentation-schema.r1.txt`. **Proves:** SC-004, FR-018.

Quote the red run of `Seraphis_PresentationSchemaRevision` first. Copy the reviewed listing into place: UTF-8, LF, one final newline. Then one build and
the whole `[presentation]` filter through `run-gate.js`: green. Compare the bytes in the file with a second listing written by the case.

**Gate:** NATIVE. Expected reds: none.

---

## G9 — Source checks and documents (sequential)

### T080 — `phase13-sources.test.mjs`

**Files:** new `evidence/phase13-sources.test.mjs`. **Proves:** SC-040, the scope half of SC-034.

One test per rule of plan §7.3, "`phase13-sources.test.mjs`", all bullets, **each called first on a seeded negative in memory**. Models: the
functions of `specs/krate-demo-phase11/evidence/phase11-sources.test.mjs`. The rules in short: OFF text equals the phase base's; no Win32, platform
tooltip, Profundum or fixture include; no presentation header under `src/processor/`; window helper without `ShowWindow` and `WS_VISIBLE`; no
`SendInput` or posted message; only the session creates a controller or an editor; no view class outside `src/ui/presentation_*.h` (DS11); of the
tests that exist at the phase base only the roster case and `tests/CMakeLists.txt` changed; no product call of a seam; every conformance check is
called; Appendix A and the listing agree both ways; the review file is complete; each "Proved by" name is a real case; `v1.lock.json` has no
diff; the documents of T081; the listing rule after the closing commit; PD13's three scope rules with their four seeded negatives.
`compliance.md` is checked when it exists; `compliance-statements.md` always.

Run it: the document rules are red, everything else is green. Quote both lists. **Gate:** EV.

### T081 — Documents

**Files:** `specs/krate-demo/contracts/presentation-api.md`, `CLAUDE.md` (Seraphis'), `specs/Krate-demo-roadmap.md`, new
`evidence/compliance-statements.md`. **Proves:** FR-054 to FR-057, FR-060 to FR-062.

- **Contract:** the rows of plan §4's "Proved by" table gain the Seraphis case and its SC beside what stands there; the line at :871-872 gains "On
  Seraphis: `Seraphis_PresentationPanel`, SC-008 of `specs/krate-demo-phase13/spec.md`." No rule, schema or version changes.
- **`plugins/seraphis/CLAUDE.md`:** the roster section says exactly three product views plus exactly two presentation views that exist in the ON
  build only. A new short presentation section as FR-056 asks: the option, the files, the ON-only editor behaviours (the menus of the whole
  frame, the zoom menu and the right-click menu included, are drawn in the frame in Seraphis' colours), "a changed editor element needs a table
  row", the revision rule of FR-018, the test command through the profile with `run-gate.js`.
- **Roadmap:** one line in the Phase 18 section (FR-061, with Appendix A and the seven page IDs) and one note at the line on page and tab
  selection (FR-062). Both existing texts stay as they are.
- **`compliance-statements.md`:** every statement of FR-055 (§14.6 items 1, 5 and 10; `scroll_to`; DS7 with its reason; Clarifications Q5; the
  amendment of Phase 12 FR-046; the limit of DS10) and every follow-up of FR-060, with the three published-editor bugs suggested to the user as a
  separate task, and the note of R5: with two editors, the first one's Presets button can remove a browser whose Import dialog is open, in the
  published plugin too.

**The task's notes carry the text of `compliance-statements.md` in full** and say that `compliance.md` must hold it word for word.

**Verify:** `node --test specs/krate-demo-phase13/evidence/phase13-sources.test.mjs` green;
`node tools/lint-serial-test-runs.js` and `node tools/lint-test-scope.js` green for the new command text. **Gate:** NATIVE.

---

## G10 — Integration (sequential, last)

### T090 — `demo-ci.yml`

**Files:** `.github/workflows/demo-ci.yml`; `tools/hooks/guard-ci-gates.js` only if its lint asks. **Proves:** FR-058. Written, **not pushed**.

Plan §8.4, three edits in job `native-windows`: `Seraphis seraphis_tests` in "Build native targets"; `Seraphis.vst3` in the loop of the positive
control; the step "Run Seraphis editor and presentation tests" after Profundum's, with its own profile
`${{ runner.temp }}/seraphis-profile`, a seed under `Krate Audio/Seraphis` that must come out unchanged, a seed copy and an `--out` folder of its own, the six tag
groups each with every exclusion, `run-gate.js`, and `# gate-all-ok: CI, six tag groups`. The notices name Seraphis. The job's 60 minutes stay.

**Verify:** the file parses as YAML with the parser that the earlier phases' notes used (`npx --yes yaml@2.6.1 valid < .github/workflows/demo-ci.yml`);
`node tools/lint-gate-mirrors-ci.js`, `node tools/lint-serial-test-runs.js`, `node tools/lint-test-scope.js`, `node tools/lint-tidy-scope.js` green.
**Gate:** TOOLING.

### T091 — `lanes.md` and the PENDING-CI list

**Files:** new `evidence/lanes.md`. **Proves:** FR-065's register.

One entry per lane, in the order of the close: SC ids, what the user does first, the exact command, the record.

| Lane | SC | First | Command |
|---|---|---|---|
| O13 | 032, 033, 035 | code committed; nothing else running | `node specs/krate-demo-phase13/evidence/off-tree.mjs` |
| A13 | 028 | nothing else running | `node specs/krate-demo-phase13/evidence/lane-a13-asan.mjs` |
| B13 | 036 | code committed | `node specs/krate-demo-phase13/evidence/lane-b13-build.mjs` |
| W13 | 029 | **the user** unlocks the desktop, turns notifications off and agrees to the session; B13 passed for HEAD | `node specs/krate-demo-phase13/evidence/lane-w13-window.mjs`, answer `judgement.md`, then the same with `--judge` |
| U13 | 037 | **the user** unloads Seraphis from every host; this lane installs the plugin and its presets | `node specs/krate-demo-phase13/evidence/lane-u13-off.mjs --plugin-unloaded` |
| B10 | 042 | the phase is committed | `node specs/krate-demo-phase10/evidence/lane-b10-build.mjs` |
| C10 | 042 | **the user** agrees to a desktop session | `node specs/krate-demo-phase10/evidence/lane-c10.mjs` |
| B11 | 042 | before B12, which refuses otherwise | `node specs/krate-demo-phase11/evidence/lane-b11-build.mjs` |
| B12 | 042 | B11 passed | `node specs/krate-demo-phase12/evidence/lane-b12-build.mjs` |
| C12 | 042 | B12 passed for HEAD; **the user** agrees to a desktop session | `node specs/krate-demo-phase12/evidence/lane-c12.mjs`, answer the frames, then `--judge` |
| CI | 038 | **the user** opens the roadmap pull request | none |

The file also says:
- Records are committed after a group of lanes, not between them, because a build lane's record counts only for the HEAD it names.
- **W13 is blind to a short delay.** A drawer that arrives up to 300 ms after `completed` gives a correct picture. Only SC-008 proves the order. W13 proves
  the real window and that nothing of the old position remains.
- For the user: `.git/config` of this repository has `submodule.extern/vst3sdk.url` set to a local path since an earlier probe. No script repairs it.
- What to repeat after a fix: a change under `src/controller/` or `src/ui/` repeats O13, A13, B13, W13, U13; a change of a lane script repeats
  that lane; a change under `apps/krate-demo/src/engine/` repeats B10, C10, B12, C12.
- **PENDING-CI:** SC-038, ON: `demo-ci.yml`, job `native-windows`. SC-038, no presentation code in the published bundle: `ci.yml`, job `build-windows`.
  SC-032's OFF half again: `ci.yml`, job `test-windows`.

### T092 — Closing checks

**Files:** new `evidence/records/closing.md`. No source change; a red is fixed by the closing gate's fixer in the file that owns it.

Run and quote the last line of each:
1. No `PLACEHOLDER(` under `plugins/seraphis/`; `node tools/wrap-test-unity.js --check plugins`.
2. The seven lints of SC-034, then `node tools/lint-odr.js`, `node tools/lint-serial-test-runs.js`, `node tools/lint-test-scope.js`,
   `node tools/lint-tidy-scope.js`, `node tools/lint-gate-mirrors-ci.js`. `git diff --stat` shows no baseline file.
3. The scope: `git status --porcelain` and `git diff --name-only <phase base>` against rule 1, minus what `start.md` lists.
4. `node --test "specs/krate-demo-phase13/evidence/*.test.mjs"`, all green.
5. Reconfigure `build/windows-ninja` with the option ON and both installs OFF, so that the new files are in its database, then
   `node specs/krate-demo-phase3/evidence/tidy-vacuity-check.mjs --db build/windows-ninja/compile_commands.json` exits 0, and a search of the database
   finds an entry for each new `plugins/seraphis/src/**/presentation_*.cpp`. The closing gate runs clang-tidy over the changed files; its line `-Target seraphis` with more than 0 files is SC-035's
   evidence as long as HEAD is the phase base. After the commit the main loop repeats it with `-Base <phase base>` only if a file changed since.
6. The list of deferred lanes with their commands, from `lanes.md`.

**Gate:** the closing gate, all lanes. Expected reds: none.

---

## Notes for the comply step

- `compliance.md` holds `evidence/compliance-statements.md` word for word, and one row per sub-check of the Phase 11 counterpart.
- Status until the lanes have run: SC-028 (sanitizer half), SC-029, SC-032, SC-033, SC-035 (warnings), SC-036, SC-037 and SC-042 `pending-lane`; SC-038
  `pending-ci`. No row passes on a script's unit tests alone.
- SC-041 and SC-043 (2) need their red records (`sc-041-red.md`, `sc-043-red.md`) besides the green run; FR-057 has `fr-057-red.md`.
