# Tasks: Krate Demo Phase 11, Presentation API Reference Implementation (Profundum)

**Spec:** `specs/krate-demo-phase11/spec.md` (DS1 to DS14, FR-001 to FR-059, SC-001 to SC-041, Clarifications of
2026-12-25). **Plan:** `specs/krate-demo-phase11/plan.md` (§2 architecture, §3 modules 3.1 to 3.14, §4 contracts and
listing, §6 safety, §7 tests, §8 build and CI, §10 lanes, §11 risks R1 to R13, §12 PD1 to PD18; open questions: none).
**Contract:** `specs/krate-demo/contracts/presentation-api.md` 1.0, frozen.
**Roadmap:** `specs/Krate-demo-roadmap.md` Phase 11 (:1340-1401; it does NOT integrate with the host protocol (Phase 12),
touch another plugin, or extract a shared helper (Phase 17)); Decisions log :46-101; Cross-Cutting Constraints :2117-2188.
**Date:** 2026-12-25. **Branch:** `feat/krate-demo`, HEAD at writing `79e48e401`. **Status:** DRAFT task list, nothing
implemented. **Platform:** Windows only (user ruling 2026-12-15).

---

## How to read this file

- Groups run in order. A group marked **[P]** runs its tasks at the same time; their file lists are disjoint. Every shared
  edit (both CMake lists, `controller.{h,cpp}`, every cross-module header) is made by the sequential groups G2 and G3,
  with a compiling placeholder per later file, so that the test files (G4) and the modules (G5) can be written in parallel.
- Each task section is the executor's binding instruction. Where it names a plan section, a signature block, a table or a
  PD, **that plan text binds the task as if copied here**, as amended by "Corrections to the plan". Where it names an SC,
  the spec's row binds word for word. A task never changes an FR or an SC (T001's three spec refinements excepted).
- **Order: failing test → implement → zero warnings → tests pass.** The presentation cases are all written in G4 against
  placeholder modules and are red there; G5 and G6 turn them green. "Expected reds" lists them for the gate reporter.
  **A red case fails by an assertion, never by a crash, a hang or a compile error.**
- **No probe**, **no new C++ executable** (`profundum_tests` and `krate_demo_fixture_tests` exist, so no scan root and no
  clang-tidy script changes), **no `editor.uidesc` change** (so no XSLT), **no demo-file schema change** (so no `FORMAT.md`
  edit), **no `package.json` and no root `CMakeLists.txt` change**. A task that finds it needs one: STOP AND SURFACE.
- Never commit, push or trigger CI. The main loop commits; the user opens the one roadmap pull request.

### Preconditions the main loop meets before the build stage

1. `spec.md`, `plan.md` and `tasks.md` are committed and the tree is clean (the untracked `macos.txt` and
   `specs/krate-demo-phase14/evidence/` are not this phase's and are tolerated). Phase 14 is being built in this same tree while
   this list is written: its changes are committed, and its workflow has ended, before Phase 11 starts. Two builds, two gates or
   two change sets in one tree break the gate scope, the scope fence and the one-heavy-job rule.
2. **The workflow's native gate runs behind the test profile (PD18).** `.claude/workflows/krate-demo-phase.js`,
   `NATIVE_LANE` step 3 (:663-665), runs `profundum_tests` directly. Profundum's existing editor cases then start an update
   check against the server and touch the user's preset folder (plan §6 item 2). Before G2's gate the main loop adds an
   optional `args.gate_prefix` to that step, which the fixer and comply agents also use for a single case, and passes
   `gate_prefix: "node specs/krate-demo-phase11/evidence/test-profile.mjs"`. No task edits the workflow. **T010 stops when
   this is not in place.**
3. Lane S11 runs between G1 and G2 (T004).

### Dispatch instructions (read before converting this file into groups)

- **`native_targets`:** EMPTY. **`test_targets`:** `profundum_tests`, `krate_demo_fixture_tests`. **`plugins_touched`:**
  `profundum`. Never the bundle target `Profundum`, never the spike: lane B11 builds them.
- **`args.build_tree`:** `dir` = `build/krate-demo-probes`, `configure` =
  `"C:/Program Files/CMake/bin/cmake.exe" -S . -B build/krate-demo-probes -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DSMTG_CXX_STANDARD=20 -DVSTWORK_BUILD_TESTS=ON -DVSTWORK_BUILD_KRATE_DEMO_PROBES=ON -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF -DGIT_EXECUTABLE="C:/Program Files/Git/cmd/git.exe"`.
- **Parallel groups:** G4, G5, G8. **Sequential:** G1, G2, G3, G6, G7, G9.
- **Gates by files:** G1 none (only `specs/`); G2, G3, G5, G6, G7 NATIVE; G4 NATIVE and ORCH (`probes/driver/*.mjs`); G8
  NATIVE; G9 TOOLING and, as the last group, every lane the phase touched.
- **Cost note.** The CMake edits make `tools/affected-tests.js` reach every source of `plugins/profundum`, so each native
  gate runs all non-`[long]`, non-hidden cases of `profundum_tests`. That is expected, not a defect of the scope.
- **Planned stops** (the task returns **blocked** and writes nothing further):
  - T001: a dirty tree or a type-name clash.
  - T004: always the first time, until lane S11 has a passing record.
  - T010: the gate prefix is missing.
  - T013: DS6 or DS12 does not work (spec; plan R1, R2). **No fallback of any kind.**
  - Any task that needs a frozen signature changed, or a file outside rule 1.

### Rules every task obeys (a task that breaks one is defective)

1. **Scope fence.** Only these paths change:
   `plugins/profundum/CMakeLists.txt` and `plugins/profundum/tests/CMakeLists.txt` (T010, T020, T022 only);
   `plugins/profundum/src/controller/controller.{h,cpp}` (T021 only); new
   `plugins/profundum/src/controller/presentation_*.{h,cpp}` and `plugins/profundum/src/ui/presentation_*.{h,cpp}`; new
   `plugins/profundum/tests/unit/presentation/**`; new `plugins/profundum/tests/data/presentation-schema.r1.txt` (T071);
   `plugins/profundum/tests/unit/controller/editor_layout_test.cpp` (T021 only); `plugins/profundum/CLAUDE.md` (T082);
   `apps/krate-demo/fixture-plugin/tests/fixture_bundle_test.cpp` (T083);
   `apps/krate-demo/probes/driver/{launch-env,probe-driver,launch-env.test}.mjs` (T043);
   `specs/krate-demo/contracts/presentation-api.md` (T081); `.github/workflows/demo-ci.yml` (T090);
   `specs/krate-demo-phase11/**`. **Never:** `editor.uidesc` or any other resource, `src/{processor,parameters,preset,engine,update}`,
   `src/plugin_ids.h`, `MANUAL.md`, `CHANGELOG.md`, `version.json`, `plugins/shared/**`, `tests/test_helpers/**`, `dsp/**`, any
   other plugin, the fixture plugin's sources, any lint or baseline file, `.claude/**`.
2. **Never the user's real setup.** No test loads a plugin from a system folder, contacts the update server, reads or
   writes the user's settings or ProgramData, shows a window or sends input. Every presentation case creates its
   controller through `PresentationSession` only. Every run of `profundum_tests`, a single case included, starts through
   `node specs/krate-demo-phase11/evidence/test-profile.mjs`. Scratch goes to `F:/tmp/krate-demo-phase11/`, gate logs to
   `F:/tmp/gate/`.
3. **Guard.** The body of every new file under `plugins/profundum/src` is inside `#if KRATE_PRESENTATION_API`. The token may
   be named only under `src/controller/` and `src/ui/` (`tools/lint-presentation-api-guard.js`; its file set is `dsp/include` and
   `plugins/<p>/src`, so CMake files and tests may name it).
4. **The published build does not change.** With the option OFF nothing new compiles, and every existing OFF assertion
   stays word for word.
5. **No header of `apps/krate-demo/fixture-plugin` is included** (FR-003). It is a pattern to read, never code to share.
6. **VSTGUI only** (FR-006): no Win32 name in `src/`. In the tests only `presentation_test_window.cpp` includes `windows.h`;
   never `ShowWindow`, `WS_VISIBLE`, `SendInput`, `PostMessage`, `SendMessage`.
7. **Frozen signatures.** After T010 (its two headers) and T020 to T022 (all others) every public and `friend` part of a
   header is frozen, and so are the private names T020 lists for the test access. The private part of a header belongs to
   the task that implements it in G5 or G6. A needed change to a frozen part is STOP AND SURFACE.
8. **One heavy job at a time.** A [P] task never builds C++ and never runs a suite. A sequential task may run one capped
   build of `profundum_tests` (`"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target profundum_tests -- -m:2 /nr:false`)
   and then single cases by name. Whole filters run in the gate. What may exceed 270 s runs detached, with waits of at most
   270 s.
9. **Zero warnings** (compiler and clang-tidy). A suppression carries a one-line reason on its line.
10. **Test files.** `namespace` use: `using namespace ProfundumPluginTest;` after the includes. Every `*_test.cpp` is wrapped
    with `node tools/wrap-test-unity.js --write <file>`; support files without a `TEST_CASE` stay unwrapped. Tags
    `[profundum][presentation]`, plus `[lifecycle]` for SC-015 to SC-017; never `[long]`, never `[wallclock]`. No digest over
    pixels or samples. Requests go through the real transport and codec, never directly to the provider.
11. **Never hide a red.** A case that contradicts the spec is reported, not weakened.
12. **No AI inside, no network, no input injection, no screen coordinate** in any document, message or log.
13. **ODR.** T001 searches the names of plan §2.1 and §3. A type that is not on its list gets
    `grep -rnE "(class|struct|enum class) <Name>\b" dsp plugins apps tests` first.

### Lanes (referenced by every task)

- **NATIVE** (`.claude/workflows/krate-demo-phase.js:646-688`): capped build of the test targets in
  `build/krate-demo-probes`, `tools/check-build-warnings.js` on its log, then the gate over all non-hidden cases, behind the
  profile; the six plugin lints; in the last group also `lint-odr` and clang-tidy. To run only this phase's cases (fixer):

  ```bash
  node specs/krate-demo-phase11/evidence/test-profile.mjs node tools/run-gate.js --bin build/krate-demo-probes/bin/Release \
    --share 4 --filter '[presentation]~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' profundum_tests
  ```
  One case: `node specs/krate-demo-phase11/evidence/test-profile.mjs build/krate-demo-probes/bin/Release/profundum_tests.exe "<case>"`.
- **ORCH** (`:633-644`): `apps/krate-demo` type check, lint, vitest, contract tests, checks. Reached in G4 and G9 only because
  T043 edits `probes/driver/`; the driver's own test is `node --test`, run by T043.
- **TOOLING** (`:690-696`): workflow YAML validity and the three scope lints.
- **Main-loop lanes no agent of the workflow runs:** S11, O11, A11, B11, W11, U11 and CI ("Lanes at close", T091).

### Corrections to the plan made in this task list (binding; no FR or SC changes, no assertion dropped)

1. **SC-018 (ASan) and SC-022 / SC-023 (OFF tree, fingerprints) are main-loop lanes A11 and O11.** Plan §7.3 calls them
   "native, agent". Each is a cold or near-cold build plus a suite, far above five minutes, and the workflow gives every
   measurement above about five minutes to the main loop, which is the agent that runs them, alone, as SC-018 asks. Their
   scripts are written in G4 (T046, T047). The ON half of SC-022 is the closing gate.
2. **The conformance checks, the oracle and the session have their headers frozen by T022**, so the ten test files are
   written at the same time.
3. **`presentation_view_state.h` is header-only** (plan §2.1 lists no `.cpp`): its three functions are `inline`. T020 writes
   placeholder bodies, T056 the real ones.
4. **The listing is written by a hidden case**, `Profundum_PresentationSchemaListingWrite` (`[.][presentation-listing]`), into
   the file named by the environment variable `PROFUNDUM_PRESENTATION_LISTING_OUT`; without the variable it fails. Tests
   never write into the source tree by themselves.
5. **Order of the lanes at close:** commit, O11, A11, B11, W11, U11. O11 comes first because it is the first time the OFF
   tree sees the change. (S11 ran before the code.)

### Expected reds, by gate (for the gate reporter)

| Gate after | Expected red | Green from |
|---|---|---|
| G2, G3 | none. The two reduced cases `Profundum_PresentationOptionMenus` and `Profundum_PresentationMenuPicks` are green; `Profundum_Editor_PageSwitch` is green | |
| G4, G5 | any case whose name begins with `Profundum_Presentation` (all of T033 to T042). Every other case must be green | G6 |
| G6 | only `Profundum_PresentationSchemaRevision` (the listing does not exist yet) | G7 (T071) |
| G7 to G9 | none | |

Any other red, a crash, a hang or a compile error is a real red.

---

## Dependency overview

```
G1 (seq)  T001 start record, spec refinements   T002 test-profile.mjs   T003 lane-common + lane S11 script
          T004 PLANNED STOP: the main loop runs lane S11
G2 (seq)  T010 CMake ON block, parent window, minimal session   T011 red reduced menu cases
          T012 PresentationMenus (DS6, DS12)                     T013 verdict or STOP
G3 (seq)  T020 all src headers + placeholder .cpp   T021 controller wiring + DS7   T022 all test headers + placeholders
G4 [P]    T030 session + access     T031 oracle            T032 conformance checks   T033 menus cases
          T034 schema cases         T035 errors cases      T036 tabs cases           T037 highlight cases
          T038 popup cases          T039 tooltip cases     T040 state cases          T041 lifecycle cases
          T042 threads cases        T043 seedFiles         T044 lanes B11 + U11      T045 lane W11
          T046 lane A11 (ASan)      T047 lane O11 (OFF tree)
G5 [P]    T050 schema + texts   T051 operations + seams   T052 bindings   T053 overlays
          T054 editor facade    T055 service              T056 view state
G6 (seq)  T060 provider: queries, admission, tick   T061 provider: actions, events   T062 provider: popups, closing
G7 (seq)  T070 identifier review   T071 listing r1
G8 [P]    T080 phase11-sources.test.mjs   T081 presentation-api.md   T082 CLAUDE.md   T083 fixture bundle case
G9 (seq)  T090 demo-ci.yml (NOT pushed)   T091 lanes.md + PENDING-CI   T092 closing checks
          -- the main loop: commit, O11, A11, B11, W11, U11 --   -- the user: the roadmap pull request (CI) --
```

### SC → task map

| SC | Case written in | Implemented in | Lane |
|---|---|---|---|
| SC-001 | T034, T032 | T050, T055, T060 | NATIVE |
| SC-002, SC-003 | T034 | T050, T052 (`view_not_bound`: T061) | NATIVE |
| SC-004 | T034 | T050, T060, T071 | NATIVE |
| SC-005 | T035, T032 | T060, T061 | NATIVE |
| SC-006 | T036 | T054, T061, T062 | NATIVE |
| SC-007, SC-033 | T037 | T052, T053, T054 | NATIVE |
| SC-008 | T037 | T053, T061 | NATIVE |
| SC-009, SC-034 | T011 (reduced), T033 | T012, T054, T062 | NATIVE |
| SC-010, SC-039, SC-040 | T038 | T062 | NATIVE |
| SC-011 | T039 | T053, T054, T061 | NATIVE |
| SC-012 | T040, T032 | T056, T061 | NATIVE |
| SC-013 | T040 | T061, T062 | NATIVE |
| SC-014 | T040 | T051, T055, T060 | NATIVE |
| SC-015, SC-016, SC-017 | T041, T032 | T055, T062 | NATIVE |
| SC-018 | T046 (script) | | A11 |
| SC-019, SC-021 | T042 | T061 | NATIVE |
| SC-020 | T042, T080 (source half) | T051, T060 | NATIVE, node |
| SC-022 | the closing gate (ON), T047 (script, OFF) | T021 | NATIVE, O11 |
| SC-023 | T047 (script) | | O11 |
| SC-024 | T092 | | node |
| SC-025 | T092 and the closing gate (ON log, clang-tidy), T047 (OFF log) | | NATIVE, O11 |
| SC-026 | T044 (script), T083 | | B11 |
| SC-027 | T003, T044 (scripts) | | S11, U11 |
| SC-028 | T045 (script), T043 | | W11 |
| SC-029 | T090 | | CI |
| SC-030 | T080 | T081, T082 | node |
| SC-031 | T040 | T061, T062 | NATIVE |
| SC-032 | T032, T035 | T060 | NATIVE |
| SC-035 | T040 | T061 | NATIVE |
| SC-036 | T034 | T050 | NATIVE |
| SC-037 | T030, T041 | T030 | NATIVE |
| SC-038 | T041 | T054 | NATIVE |
| SC-041 | T039 | T012, T053 | NATIVE |

**FR without a case of its own:** FR-001 to FR-006 T010, T020, T021, proved by T080, T092, B11, U11; FR-039 T055; FR-047 T081;
FR-048 T083; FR-049 T090; FR-050 T082; FR-051 T032, T080; FR-055 T070, T080; FR-056 T030. Every other FR: the SC that names it.

---

## G1 — Phase start (sequential)

### T001 — Start record, name check, three spec refinements

**Files:** new `specs/krate-demo-phase11/evidence/records/start.md`; `specs/krate-demo-phase11/spec.md`.
**Proves:** the phase base that every lane script reads; plan §3.12, last row.

No test (a record and a document). From the repository root:
1. `git status --porcelain=v1 --untracked-files=all`: nothing but `macos.txt`, `specs/krate-demo-phase14/evidence/**` and this
   phase's own folder. Anything else: STOP AND SURFACE.
2. `git rev-parse HEAD` is the phase base. `node --version` is v24.x. Record from `build/krate-demo-probes/CMakeCache.txt` and
   `build/windows-x64-release/CMakeCache.txt` the lines `KRATE_PRESENTATION_API`, `VSTWORK_COPY_TO_VST3_FOLDER`,
   `VSTWORK_INSTALL_PRESETS` (the first tree: ON, OFF, OFF; the second must not say ON for the first option).
3. Name check: `grep -rnE "(class|struct|enum class) (Presentation(Service|Provider|Operations|Editor|Bindings|Menus|HighlightView|TooltipView|ViewState|Row|TestSeams|TestAccess|TrackedMutex|LockProbe|UiThreadCheck|Session)|ScopedExpectedUiThreadViolation|ViewKey|ViewKeyKind|ViewClass|RectSource|HighlightMark|BoundView|MenuCloseResult|TooltipLook|TooltipLayout|QueuedOperation|PendingOpen|ConformanceHooks|NeverShownParentWindow)\b" dsp plugins apps tests`.
   Accepted today: `BoundView` in `plugins/seraphis/tests/unit/parameter_surface_test.cpp` (another binary) and
   `ScopedExpectedUiThreadViolation` in the fixture plugin (namespace `Krate::DemoFixture`). A hit in namespace `Profundum`,
   `Profundum::UI` or `ProfundumPluginTest`: STOP AND SURFACE.
4. Three edits to `spec.md`, nothing else in it:
   - "Success criteria", first paragraph: the run command becomes the one of "Lanes" above, with the reason in half a
     sentence (`tools/run-gate.js:91-93` refuses a filter without the four timing exclusions).
   - Overview and FR-050: "two" ON-only editor behaviours become three; the third is the SDK's right-click menu, which is
     drawn inside the frame because the menu theme applies to the whole frame (plan PD16).
   - FR-057, one bullet more: an `open` that shares its menu with another operation ends `cancelled`, `operation_cancelled`,
     `superseded` when that other operation's cancel or timeout closes the menu (plan PD8).
5. Write `start.md`: `# Phase 11 start record (T001)`, `## Phase base: <40-hex sha>` (the form `phaseBase()` reads), `## Starting status`,
   `## Tools`, `## Build trees`, `## Name check`, `## Spec refinements`, `## Date`.

**Gate:** none.

### T002 — The redirected, seeded test profile

**Files:** new `specs/krate-demo-phase11/evidence/test-profile.mjs`, new `specs/krate-demo-phase11/evidence/test-profile.test.mjs`.
**Proves:** plan §6 item 2 and PD18, on which every later gate and lane depends.

**Failing test first** (`node --test`, all under a temporary directory, with `process.execPath` as the child):
- the child sees `APPDATA`, `LOCALAPPDATA` and `USERPROFILE` pointing below the new profile directory; a base environment
  that spells a name `AppData` yields exactly one such key;
- `Krate Audio/Profundum/update_state.json` exists before the child starts, and `last_check_epoch` is within 5 s of now;
- output and exit code pass through (child exits 0, 1, 7); the wrapper prints nothing of its own;
- a child that rewrites the seed: a last line that begins `GATE RED settings:` and exit 1, also when the child exited 0;
- the profile directory is gone afterwards in each case;
- `makeProfile` twice gives two directories; no command on the command line: usage, exit 2.

**Implementation:** Node built-ins only. Exports `makeProfile({root = 'F:/tmp/krate-demo-phase11', baseEnv, now})` →
`{dir, env, seedPath, seedBytes}`, `seedUnchanged(profile)`, `removeProfile(profile)`, `runWithProfile(command, args, options)`. The
seed is written by the existing `seedUpdateState` of `apps/krate-demo/probes/driver/launch-env.mjs:78`. The child is spawned without a
shell, stdio inherited. The command line is `test-profile.mjs <command> [args...]`. No detached child, no network.

**Verify:** `node --test specs/krate-demo-phase11/evidence/test-profile.test.mjs`. **Gate:** none (`specs/`).

### T003 — Lane helpers and lane S11 (base screenshots)

**Files:** new `specs/krate-demo-phase11/evidence/lane-common.mjs`, new `specs/krate-demo-phase11/evidence/lane-s11-base-shots.mjs`,
new `specs/krate-demo-phase11/evidence/lane-s11.test.mjs`.
**Proves:** the base half of SC-027.

**Failing test first** (`lane-s11.test.mjs`): the pure function `judgeBase(images)` fails with 0 images, fails with a missing
hash, passes with a hash per image, and reports without failing whether each image equals the committed one;
`requireLaneRecord(name, head, readJson)` refuses a missing record, a record with `passed: false` and one for another HEAD.

**Implementation.**
- `lane-common.mjs` re-exports the helpers of `specs/krate-demo-phase10/evidence/lane-common.mjs` (busy machine, tools, hashes, JSON
  writer, HEAD, listings, `checkInstallsOff`, tree and root constants) and the functions of `test-profile.mjs`. It defines
  `RECORDS_DIR` = this phase's `evidence/records`, `phaseBase()` over this phase's `start.md`, `requireLaneRecord` and
  `requireLaneB11ForHead` (plan §10).
- `lane-s11-base-shots.mjs`: refuses on a busy machine (exit 2). Checks that `git diff <phase base> -- plugins dsp cmake CMakeLists.txt`
  is empty and nothing untracked lies there, so that it renders the unchanged editor (exit 2 otherwise). Capped build of target
  `profundum_tests` in `build/windows-x64-release`, normal environment, never an explicit configure. Then, with a test profile,
  `node tools/gen-screenshots.js profundum --no-build --out F:/tmp/krate-demo-phase11/base`. Writes `records/lane-s11/result.json`: HEAD, phase
  base, binary hash, a SHA-256 per image, equality with `plugins/profundum/images/`, the seed comparison, `passed`. Exit 0, 1
  or 2. The folder `base` is kept: lane U11 compares with it.

**Verify:** `node --check` on both, `node --test` on the test file. Do not run the lane. **Gate:** none.

### T004 — Planned stop: the main loop runs lane S11

**Files:** none written (reads `specs/krate-demo-phase11/evidence/records/lane-s11/result.json`).

If the record exists, says `passed: true`, names the phase base of `start.md`, and `F:/tmp/krate-demo-phase11/base` holds every image it
lists with the recorded hash: return done. Otherwise return **blocked** with notes: "main loop: run
`node specs/krate-demo-phase11/evidence/lane-s11-base-shots.mjs` with nothing else running, then resume with
`args.unblock: ["T004"]`". S11 must come before the first code change, because afterwards the base render cannot be made from
this tree. T010 repeats this check, so an unblocked T004 cannot skip the lane.

**Gate:** none.

---

## G2 — Proof of DS12 and DS6 (sequential)

The first code of the phase answers one question: does a never-shown real frame work, and can a generic option menu be closed
through its modal session with its completion intact? (Spec DS6, DS12; plan §7.4 item 1, R1, R2.)

### T010 — CMake ON block, the never-shown parent window, a minimal session

**Files:** `plugins/profundum/CMakeLists.txt`, `plugins/profundum/tests/CMakeLists.txt`; new
`plugins/profundum/src/ui/presentation_menus.{h,cpp}` (placeholder); new
`plugins/profundum/tests/unit/presentation/{presentation_test_window,presentation_session}.{h,cpp}` and `presentation_menus_test.cpp` (comment only).

0. **Checks before anything is written.** (a) T004's check of the S11 record. (b) `grep -n "gate_prefix" .claude/workflows/krate-demo-phase.js`
   has a hit in the native gate step. One missing: return **blocked** naming it (precondition 2).
1. **CMake** exactly as plan §8.1. The plugin block follows the `krate_plugin_core(profundum_core ...)` call: `target_sources` with
   `src/ui/presentation_menus.{h,cpp}` for now, and `target_link_libraries(profundum_core PUBLIC krate_presentation_vst3)`. The test block
   stands before `krate_test_pch(profundum_tests)` and `krate_test_unity(profundum_tests)`: the files above, `nlohmann_json::nlohmann_json` and the
   two definitions `PROFUNDUM_TEST_DATA_DIR` and `PROFUNDUM_DEMO_METADATA`.
2. **`presentation_menus.h`**: the full class and `makeMenuTheme`, exactly plan §3.9 (frozen from here), with a forward declaration of
   `Profundum::PresentationTestAccess`. The `.cpp` compiles and does nothing: `open` returns false, `close` returns
   `NotClosed`, `openRow` -1, `fullyDrawn` false, `makeMenuTheme` a default theme.
3. **`presentation_test_window`**: `NeverShownParentWindow` (a Win32 window class of its own, `WS_POPUP` without `WS_VISIBLE`, at
   -32000, -32000, client size settable, destroyed in the destructor, handle as `void*` so that `windows.h` stays in the `.cpp`) and
   `bool pumpUntil(const std::function<bool()>& predicate, std::chrono::milliseconds limit = 10 s)`, which dispatches this
   thread's messages and sleeps at most 1 ms between empty looks. The only file that includes `windows.h`; it is not wrapped.
4. **`presentation_session`, minimal**: declares, in this order, `ScopedSettingsDirRedirect` (`tests/test_helpers/scoped_settings_dir.h`), the
   seed (`Krate Audio/Profundum/update_state.json`, `last_check_epoch` = now, written before `initialize`), temporary preset
   directories, the `Controller` with `replacePresetManagerForTest`, a recording component handler (`RecordingComponentHandler`,
   `profundum_test_fixture.h:402`), the in-memory zoom store (`SharedInMemoryZoomStore`), the parent window, `StubPlugFrame`
   (`tests/test_helpers/editor_zoom_probe.h:65`) and the editor opened on the window. Accessors `controller()`, `editor()`, `frame()`,
   `handler()`, `closeEditor()`. Its destructor closes the editor, releases the controller, then makes the SC-037 comparison with
   `CHECK`: seed byte-equal, no other file in the redirected folder.

**Verify:** one capped build; `Profundum_Editor_PageSwitch` still passes. **Gate:** NATIVE after the group.

### T011 — Red: one menu opens, is drawn, closes, takes a pick, is dismissed

**Files:** `plugins/profundum/tests/unit/presentation/presentation_menus_test.cpp`.
**Proves:** the reduced SC-009 and SC-034, red against a `close()` that does nothing.

The cases create the session, construct `UI::PresentationMenus` on `frame()` themselves, call `installTheme(editor->getUIDescription())` and
`addMenu(0, <the AnchorWaveform menu under anchor-group>)`.
- **`Profundum_PresentationOptionMenus`** (reduced): `frame()->getPlatformFrame() != nullptr` and the frame's size is not empty (DS12);
  `open(0)` is true; `getModalView()` is new; `openRow() == 0`; `fullyDrawn()` is false at once and true after `pumpUntil`; the menu's
  view lies inside the frame; `close() == Closed`; `getModalView() == nullptr`; `openRow() == -1`; `close()` again gives
  `NothingOpen`; the handler recorded 0 `beginEdit`, `performEdit`, `endEdit`.
- **`Profundum_PresentationMenuPicks`** (reduced): open; select another row with `CDataBrowser::setSelectedRow` and dispatch a Return key
  event through `CView::dispatchEvent`; then `close()` at once, without a pump: exactly one `beginEdit`, `performEdit`,
  `endEdit`, with that row's normalized value, and no modal view. Then open, dispatch Escape, pump: closed, 0 further edits.

Wrap the file. **Verify:** one build; both cases are red **by an assertion** (`open(0)` false). Quote the failing lines.

### T012 — `PresentationMenus`: open, close, theme

**Files:** `plugins/profundum/src/ui/presentation_menus.{h,cpp}`.
**Proves:** FR-025, FR-043, FR-059 (menu half), DS5, DS6.

Implement plan §3.9 completely: the guarded `popup(callback)` and the shown test through `getModalView()`; the foreign right-click
menu (`removeAllAnimations` on it before a popup, never closed by `close`); the session identifier from an empty session begun and
ended in `onOptionMenuPrePopup`, plus one; `closeOtherPopup` called there; `onOptionMenuPostPopup`; `onOptionMenuSetPopupResult` returning
`selectedIndex < 0`; the close algorithm steps 0 to 5 in order; `fullyDrawn`; `makeMenuTheme` with the table of colour fields and
`label-font`; `installTheme` only with a platform frame. `setupGenericOptionMenu(false)` is never called. The destructor
unregisters from every menu.

**Verify:** one build; both cases of T011 green, each run once.

### T013 — The verdict on DS6 and DS12

**Files:** new `specs/krate-demo-phase11/evidence/records/ds6-ds12.md`.

Write what was run (case names, last output lines) and answer in one line each: a never-shown parent gives a usable platform
frame and running timers (DS12); ending the stored session removes the menu, runs its completion and loses no pick (DS6).
**If either answer is no: STOP AND SURFACE**, status blocked, with the observed value and the VSTGUI `file:line` where the source
and the observation part. No simulated input, no native menu, no second menu widget, no shown window.

**Gate:** NATIVE. Expected reds: none.

---

## G3 — Scaffold (sequential)

### T020 — Every source header, frozen, with placeholder bodies

**Files:** `plugins/profundum/CMakeLists.txt`; new `plugins/profundum/src/controller/presentation_schema.{h,cpp}`,
`presentation_parameter_texts.h`, `presentation_view_state.h`, `presentation_operations.{h,cpp}`, `presentation_provider.{h,cpp}`,
`presentation_service.{h,cpp}`, `presentation_test_seams.{h,cpp}`; new `plugins/profundum/src/ui/presentation_bindings.{h,cpp}`,
`presentation_overlays.{h,cpp}`, `presentation_editor.{h,cpp}`.

- Headers exactly as the blocks of plan §3.2 to §3.11, each body inside `#if KRATE_PRESENTATION_API`.
- **Frozen private names**, which the test access reads: `PresentationService::seams_`, `provider_`
  (`std::unique_ptr<PresentationProvider>`), `editor_` (`std::unique_ptr<UI::PresentationEditor>`), `tickCount_` (`std::uint64_t`, raised once per finished
  tick, UI thread); `PresentationProvider::raiseSchemaGeneration()`; `UI::PresentationEditor::rebind(...)` and `menus_`;
  `UI::PresentationMenus::storedSession_`. `Controller::presentation_` comes with T021.
- **Placeholder bodies**, each file with the comment line `PLACEHOLDER(T0xx)` naming its owner: no throw, no crash, no wrong
  success. `presentationRows()` is empty; `buildPresentationSchema` has no element; `invoke` returns `kNotInitialized`; `setReceiver`
  returns `kResultFalse`; the eleven operations answer `action_execution_failed`; `bind` binds nothing; the editor facade does
  nothing; `start`, `stop`, `editorOpened`, `editorClosing` do nothing. `presentation_test_seams` may be complete at once (T051 owns it).
- The `target_sources` block lists all files of plan §2.1.

**Test:** none of its own; the existing two presentation cases stay green. **Verify:** one build, zero warnings; `node tools/lint-odr.js`
and `node tools/lint-presentation-api-guard.js` exit 0.

### T021 — Controller wiring and DS7

**Files:** `plugins/profundum/src/controller/controller.{h,cpp}`, `plugins/profundum/tests/unit/controller/editor_layout_test.cpp`.
**Proves:** FR-007 (the interface), FR-042 (page and tab), FR-044, DS7; the frame of FR-045.

**Failing test first.** In `Profundum_Editor_PageSwitch`, the block "Close / reopen within the session": under
`#if KRATE_PRESENTATION_API` the reopened editor has page 0, tab 0, the page strip on segment 0, the tab strip on segment 0, MAIN visible,
ADVANCED hidden. The `#else` branch holds today's assertions word for word. Red in the ON tree (it reads page 1, tab 2).

**Implementation:** plan §3.1 in full: the base class, the constructor and out-of-line destructor, the two transport methods
forwarding to the service, `showPageAndTab`, `presetBrowserIsOpen`, `closePresetBrowser`, the `friend`, `presentation_`, `DEF_INTERFACE`, and the
six hooks of its table in the stated position (first or last statement). Everything guarded; with the option OFF the
preprocessed class is what it was. `panel_sub_controller` does not change.

**Verify:** one build; `Profundum_Editor_PageSwitch` and `Profundum_EditorZoom` green.

### T022 — Every test support header, a placeholder per test file

**Files:** `plugins/profundum/tests/CMakeLists.txt`; `plugins/profundum/tests/unit/presentation/presentation_session.h`; new in the same folder
`presentation_test_access.{h,cpp}`, `presentation_oracle.{h,cpp}`, `presentation_conformance_checks.{h,cpp}` and the files
`presentation_{schema,errors,tabs,highlight,popup,tooltip,state,lifecycle,threads}_test.cpp` (comment only).

Freeze these headers (plan §7.1), each function with a compiling placeholder in its `.cpp` that ends in a Catch2 `FAIL("PLACEHOLDER(T03x)")`:
- **Session:** constructor options `{editor: real | headless | none, startController: bool}`; `openEditor`, `closeEditor`, `drain`,
  `reinitialize`, `terminateController`, `setZoom(int percent)`, `setContentScale(float)`, `transport()`, `call(operationName, json) -> json`, one typed helper
  per operation (`negotiate`, `capabilities`, `schema`, `state(ids)`, `perform`, `setState`, `clearAll`, `reset`, `operation(id)`, `cancel`,
  `lifecycle`), `takeEvents()`, `endedOperations()`, `setClock(...)` / `advanceClock(...)`, `edits()`, `clearEdits()`, `frame()`, `controller()`,
  `redirectedFolder()`; the free pure function `compareSettings(seedBefore, folder) -> std::vector<std::string>` (empty = unchanged).
- **Access:** one static function per row of the table in plan §3.7, nothing more.
- **Oracle:** `expectedRect(session, id)`, `overlayRects(frame)`, `overlayCount(frame)`, `tooltipView(frame)`, `readViews(session) -> PresentationState`,
  `userSelectPage/Tab`, `userOpenMenu`, `userPickRow`, `userDismissMenu`, `renderFrame(...)`, `pixelAt(...)`; the lists of the 13 menus, 18
  regions and 14 sections with the spec's identifiers and their labels, tags and classes, written by hand and not read
  from the row table.
- **Conformance:** `ConformanceHooks` and the six `check...` functions of plan §7.1. This header and its `.cpp` include no Profundum
  header.

CMake: all files in the ON block. **Verify:** one build, zero warnings; the presentation cases of T011 and
`node tools/wrap-test-unity.js --check plugins` green.
**Gate:** NATIVE. Expected reds: none.

---

## G4 — Test support, red cases, lane scripts [P]

Common to T033 to T042: write the case named in plan §7.2 with every assertion of the spec's SC row; the lines below give
the numbers that decide it. Rule 10 applies. No build here. **Gate for T030 to T042:** NATIVE, which compiles the group. **Expected red until G6** (see the
table above). A case that would run above 15 s is split into cases with a suffix, never tagged `[long]`.

### T030 [P] — Session and test access

**Files:** `plugins/profundum/tests/unit/presentation/presentation_session.cpp`, `presentation_test_access.cpp`.
**Proves:** FR-056, SC-037's per-case half, DS12.

Complete the session of T010 behind T022's header. Requests go to `IPresentationTransport` obtained with `queryInterface`, through
`PresentationHostAdapter` or the shared codec. The recording receiver keeps every raw event document. `drain()` pumps until
`tickCount_` has risen by one and then `REQUIRE`s it within 10 s, so a red case ends quickly. `onOperationEnded` is installed
before `initialize` and writes into a list with a lock of its own. `terminateController` keeps the controller alive for the later
`closeEditor`. `reinitialize` replaces the preset directories again. The destructor never throws and reports `compareSettings` with
`CHECK`. The headless mode uses `HeadlessEditor` (`plugins/profundum/tests/ui_tree_helpers.h`) and is used by SC-038 only.

### T031 [P] — Oracle

**Files:** `presentation_oracle.cpp`.

Everything is computed from the live views, the controller's getters and the frame's children; nothing is asked from the code
under test. Rectangles: sum of origins from the template root (as `walkBuilt`, `editor_layout_test.cpp:277-310`); a tab is the strip's width
divided by its segment count; `section.motion` and `section.morph_modulation` are the union of their controls. `readViews`: selected from the
strips and the visible containers, `open` from the modal view and the browser, tooltip and highlights from the overlay views.
User-side changes are direct calls on live views (spec, "A user-side change"). Offscreen rendering as `editor_screenshot.h` does it.

### T032 [P] — Conformance checks

**Files:** `presentation_conformance_checks.cpp`.
**Proves:** FR-051; the common halves of SC-001, SC-005, SC-012, SC-015, SC-032.

The six checks of plan §7.1's table, using only `ConformanceHooks` and the contract headers. They pick their elements out of the
returned schema and state. `checkBounds` runs the whole table of SC-032 (128 / 129 characters, 8 / 9 segments, 48 / 49; 4096 / 4097;
0, 1, 64, 65 changes; 0, 1, 600000, 600001; 0, 1, 60000, 60001; 0, 1, 2^31 - 1, 2^31; 1048576 / 1048577 bytes; unknown argument key;
arguments on an action without any; an unknown operation name) and searches every document for `forbiddenText` and for
`0x` addresses. `checkErrors` runs each precedence pair together with its control request.

### T033 [P] — Menus: SC-009, SC-034

**Files:** `presentation_menus_test.cpp` (replaces the reduced bodies of T011; the assertions of T011 stay, through the API).

- `Profundum_PresentationOptionMenus`, 13 menus: `open` answers `pending`; no terminal event while alpha < 1; `completed` at 1 and state
  `open: true`; the menu inside the frame at zoom 100 and 200, each with scale 1 and 2; API `close` completed ⇒ view gone; a user-side
  open is reported without `operationId`; a second menu, and the browser, close the first and report that first; 0 edits
  over the whole case; a wrong `storedSession_` (test access) ⇒ `failed`, `action_execution_failed`, `popup_not_closed`, state `open: true`.
- `Profundum_PresentationMenuPicks`, 13 menus × opened by the API and by a user: a pick gives exactly one edit triple with the row's
  value, then a close event without `operationId`; a dismissal before "fully drawn" gives `failed`, `closed_by_user`, 0 edits; a
  pick followed without a pump by API `close`, a page change, a reset, the editor closing, `terminate`: the value arrives exactly
  once.

### T034 [P] — Schema: SC-001, SC-002, SC-003, SC-004, SC-036

**Files:** `presentation_schema_test.cpp`.

- `Profundum_PresentationDiscovery`: `checkDiscovery`; the capability report equals FR-009 field by field (8 capabilities, plugin
  `profundum`, `[demo_focus]`, maximum 8, six editor-independent operations); equal with and without an editor.
- `Profundum_PresentationSchemaMatchesEditor`: 275 elements, 5 / 14 / 96 / 14 / 18 / 128 by type; elements per section:

  | Section | Controls and popups (popups) | Section | Controls and popups (popups) |
  |---|---|---|---|
  | `header` | 4 (1: the browser) | `mass` | 2 |
  | `the_mass` | 10 | `sub_anchor` | 8 (1) |
  | `the_anchor` | 3 (1) | `stereo_output` | 13 (2) |
  | `bass_morph` | 6 (1) | `pitch_envelopes` | 20 (1) |
  | `core_spectrum` | 10 | `morph_behaviour` | 2 |
  | `excitation_fold` | 4 | `motion` | 15 (3) |
  | `shape_character` | 4 (1) | `morph_modulation` | 9 (3) |

  (counted in `editor.uidesc` for this list; the sum is 110 = 109 bound views and the browser). Both directions over the live
  tree, only `held-at-a` excepted. Seeded through `rebind`: one wrong key leaves exactly that row unbound and its action answers
  `view_not_bound`; a table without one row fails the reverse check.
- `Profundum_PresentationRelatedParameters`: `PROFUNDUM_DEMO_METADATA` with `schemaVersion` 1 first; every related semantic ID exists and
  belongs to the VST ID the bound view has; all 91 covered; the five pages and parents equal; labels and descriptions equal byte
  for byte. The comparison is a function, called once more with a label and with a description that differ by one character.
- `Profundum_PresentationSchemaRevision`: the built schema equals `presentation-schema.r1.txt` (format: plan §4; the reader accepts CRLF); two
  calls equal; wrong `schemaRevision` and `schemaGeneration` ⇒ `schema_revision_mismatch` with both values; the files are exactly `r1`..`rN`; seeded
  missing and surplus file. Plus the hidden case of correction 4.
- `Profundum_PresentationElementText`: identifier valid, label 1 to 64, description 1 to 512, SC-032's search finds nothing; one seeded
  hit per search rule.

### T035 [P] — Errors and bounds: SC-005, SC-032

**Files:** `presentation_errors_test.cpp`.

`Profundum_PresentationErrors`: `checkErrors`, then the spec's code table with Profundum's elements; `expand`, `collapse`, `scroll_to` and every
unlisted action on one element of each type ⇒ `unsupported_action`; the seven pairs of SC-005 with both requests each; the state
document after each failure equals the one before. `Profundum_PresentationBounds`: `checkBounds` with `forbiddenText` = the tag numbers
9000 to 9999, the VSTGUI and Profundum view class names, the control-tag names and the hyphenated `uidesc-label`s of `editor.uidesc`; the three titles that SC-032 exempts in the schema document are `forbiddenOutsideSchema`.

### T036 [P] — Tabs: SC-006

**Files:** `presentation_tabs_test.cpp`.

`Profundum_PresentationTabSelection`: all six page / tab combinations: container visibility, strip segment, controller, reported state
agree; a nested tab can be selected while MAIN shows (FR-020). The four departures of the SC-006 table, each once by the host
and once by a user, with a menu, a tooltip and a highlight on the page left: exact event list popup, tooltip, highlight, then
the tab change; with `operationId` in the host run, without it in the user run.

### T037 [P] — Highlights: SC-007, SC-008, SC-033

**Files:** `presentation_highlight_test.cpp`.

- `Profundum_PresentationHighlightRects` (split by suffix if needed): 147 elements in groups of 8 on their pages; each group stays shown
  through 5 zoom steps × content scale 1, 1.25, 2; expected rectangle not empty; 0.01 design units; 0.05 window pixels; a hit test
  at the centre finds the control and never the overlay.
- `Profundum_PresentationHighlightLifecycle`, test clock: persistent; timed, ended by the first tick after its time as a state change;
  8 at once; the ninth `too_many_highlights`; replacing a style or duration; a repeat without change completes without a state
  event; clear one, clear all, and then 0 overlay views in the frame.
- `Profundum_PresentationHighlightPixels`: two offscreen renders, changed = more than 2 of 255; the bars of SC-033 (1 pixel outside,
  1 pixel inside at 100 %, `#40E0FF` within 8 on four edges and four corners, 48 from the token `highlight`); with the browser open,
  equal inside its opaque panel (the view inset by 40), and outside it never the full colour.

### T038 [P] — Popups: SC-010, SC-039, SC-040

**Files:** `presentation_popup_test.cpp`.

- `Profundum_PresentationPresetBrowser`: open and close through the API complete in one tick; the PRESETS button's and the browser's
  own close route are reported without `operationId`; directory listing equal before and after.
- `Profundum_PresentationSupersededOpen`: plan §7.2's row in full: five later causes, each also through `set_presentation_state` on either
  side; the order of PD7; `defaultDisposition` "none"; a later invalid request supersedes nothing; the same menu opened twice (PD8):
  both complete in the same tick with one state event; two owners with one cancelled, and in another run one timed out: the
  other ends `superseded` and no menu is left.
- `Profundum_PresentationOpenTimeoutCancel`, test clock: for a perform action and for `set_presentation_state`: state event with
  `operationId`, then exactly one terminal event (`failed` / `operation_timeout`, or `cancelled`); `cancel_operation` answers `pending`,
  `alreadyTerminal: false` (PD6); no modal view; `open: false`; 0 edits.

### T039 [P] — Tooltips and look: SC-011, SC-041

**Files:** `presentation_tooltip_test.cpp`.

- `Profundum_PresentationTooltips` (split by content scale): 128 texts equal to the views' tooltip attribute; inside `frameDesignRect` at 5
  zoom steps × scale 1, 1.25, 2; not intersecting the element; at most 320 wide; below where it fits, else above, both seen;
  left edges within 0.01 unless clamped to the right edge; more than one line for a long text; one at a time; child order for
  highlight, menu and browser, each pair shown in both orders.
- `Profundum_PresentationLook`: `makeMenuTheme`: background `panel`, text `text`, selected background `accent`, selected text `panel`,
  disabled, title and separator `accent`, font `label-font`, each compared with the editor description. Offscreen, within 8 of 255:
  the open menu's background and selected row; the tooltip's background and frame; its text colour and font from the view.

### T040 [P] — State, reset, operations, set state, schema change: SC-012, SC-013, SC-014, SC-031, SC-035

**Files:** `presentation_state_test.cpp`.

- `Profundum_PresentationStateAndEvents`: `checkStateEqualsViews`, `checkEventRules`; then a scripted sequence of host requests and user-side
  changes: after each step the reported state equals `readViews`, one drain is enough, and the complete event list is equal in order.
- `Profundum_PresentationResetAndRestore`: the 23 start states of SC-013; a reset in the default state sends only the terminal event; a
  reset during a pending `open` leaves no menu and one terminal event for each operation; six restores in the same editor and in a
  new one.
- `Profundum_PresentationOperations`: timeout and cancel; 256 open, the 257th `too_many_pending_operations`; 256 records, the oldest dropped;
  identifiers rise over two editors and over `reinitialize()` (PD14); 300 requests without an editor each fail in the response and
  the next editor's first tick sends all 300 terminal events in order before any other event; none after `terminate` (PD17).
- `Profundum_PresentationSetState`: one section per bullet of SC-031, every per-change result compared.
- `Profundum_PresentationSchemaChanged`: `raiseSchemaGeneration` through the access: one raw `schema_changed` document with revision 1,
  generation 2, the next sequence number, no `operationId`; schema and state report 2; a request guarded with 1 is refused with both
  values.

### T041 [P] — Lifecycle: SC-015, SC-016, SC-017, SC-037, SC-038

**Files:** `presentation_lifecycle_test.cpp`. SC-015 to SC-017 also `[lifecycle]`.

- `Profundum_PresentationLifecycle`: `checkLifecycle`; the five-point table of SC-015; the closed editor's operation `cancelled` /
  `operation_cancelled` / `editor_closed`, no terminal event, readable before and after reopening; `terminate` with the editor closed;
  `terminate` with editor, menu, highlight, tooltip and an open operation: `onOperationEnded` saw it exactly once with those values, 0
  events after, 0 overlays, 0 listeners, the later close runs.
- `Profundum_PresentationMenuOpenAtClose`: close with a menu open: 0 edits, no crash; the right-click sections of plan §7.2 (a menu shown with
  `COptionMenu::popup(frame, where, callback)`): page select and reset succeed and leave it open; API `open` and `close` work above it, also
  during its own dismissal, and no modal view remains; the editor closes while it shows.
- `Profundum_PresentationDestroyDuringRequests`: 200 rounds, every request answered, 0 events after `terminate`, reference count back at its
  start; 50 rounds with one call held in the test's response stream: `terminate` returns only after it, later calls return a
  transport failure.
- `Profundum_PresentationSessionIsolation`: `compareSettings` reports a changed seed and an extra file, and nothing on an untouched folder.
- `Profundum_PresentationHeadlessEditor`: opens and closes in the headless editor; `open` on a menu ⇒ `popup_not_shown`.

### T042 [P] — Parameters, threads, automation: SC-019, SC-020, SC-021

**Files:** `presentation_threads_test.cpp`.

- `Profundum_PresentationChangesNoParameter`: every action of every element and one refused action per unsupported kind; all registered
  normalized values and the component state bytes equal; 0 edits. (Split by element range if needed.)
- `Profundum_PresentationThreads`: 1,000 operations from a second thread while a third runs `process()` with notes and automation; all end;
  view changes off the UI thread 0; presentation locks taken by the audio thread 0; seeded: `ScopedExpectedUiThreadViolation` and a
  deliberate lock on the marked thread are counted. Notes are released before the loop stops. No timing assertion.
- `Profundum_PresentationWithAutomation`: 20 parameters on both pages set the way a host does during operations; each bound view shows
  its value.

### T043 [P] — `seedFiles` for the probe driver

**Files:** `apps/krate-demo/probes/driver/launch-env.mjs`, `probe-driver.mjs`, `launch-env.test.mjs`.
**Proves:** plan §3.12 row 8; needed by lane W11.

**Failing cases first** in `launch-env.test.mjs`: `makeLaunchEnv({..., seedFiles: [{relativePath: 'Krate Audio/Profundum/ui_state.json', content}]})`
writes the bytes below the new `APPDATA`; without `seedFiles` the listing is what it is today; an absolute path, a drive path and a
path with `..` that leaves the folder are refused by name, and nothing is left behind; `seedEvidence` counts a declared seed file as
expected and a changed one as unequal. **Implementation:** the option in `makeLaunchEnv` (:55-76), passed through by `launchSpike`
(`probe-driver.mjs:502-517`). Phase 1's and Phase 3's callers stay as they are.
**Verify:** `node --test apps/krate-demo/probes/driver/launch-env.test.mjs apps/krate-demo/probes/driver/probe-driver.test.mjs`. **Gate:** ORCH.

### T044 [P] — Lane scripts B11 and U11

**Files:** new `specs/krate-demo-phase11/evidence/lane-b11-build.mjs`, `lane-u11-off.mjs`, `lane-b11-u11.test.mjs`.
**Proves (when run):** SC-026, SC-027.

**Failing test first:** the pure verdict functions. B11 fails when an install switch is ON, the bundle check exits 0 or 2, the case
count is not 1, pluginval exits non-zero (the exit code is the verdict) or the seed changed. U11 fails when the bundle check
exits 1 or 2, a pixel differs in either comparison, an image is missing on one side, or a hash of the S11 base changed.
**Implementation:** the B11 and U11 rows of plan §10, models `specs/krate-demo-phase10/evidence/lane-b10-build.mjs` and
`specs/krate-demo-phase3/evidence/lane-p-profundum.mjs`. Both: exit 0, 1 or 2; refuse on a busy machine and on uncommitted source changes; capped
builds in the normal environment, a test profile for everything that loads the plugin; `result.json` with HEAD, phase base and
binary hashes. B11 builds `Profundum`, `krate_demo_fixture_tests` and `krate_demo_host_spike` in the phase tree only, and lists the
system folders before and after. U11 starts only with `--plugin-unloaded`, the main loop's statement that the user has unloaded
Profundum from every host; without it exit 2. Screenshots always `--no-build --out`, never under `plugins/profundum/images/`; pixels
decoded with FFmpeg and compared with `countDiff(a, b, undefined, 0)` (`apps/krate-demo/probes/analysis/image-pair.mjs:9`).
**Verify:** `node --check`, `node --test`. Return "deferred to the main loop at close: run lane-b11-build.mjs, lane-u11-off.mjs". **Gate:** none (`specs/`).

### T045 [P] — Lane script W11

**Files:** new `specs/krate-demo-phase11/evidence/lane-w11-window.mjs`, `lane-w11-window.test.mjs`.
**Proves (when run):** SC-028.

**Failing test first:** the frame list is exactly SC-028's 14, in an order in which every element is visible when its turn
comes; two runs of 14 pass, one missing frame fails, a wrong window size for the seeded zoom fails, an unequal seed fails; the
`judgement.md` template has one line per frame with "yes / no" left open.
**Implementation:** plan §10 (W11 row and "W11's profile"), model `specs/krate-demo-phase3/evidence/lane-w-window.mjs`: `requireLaneB11ForHead`; two runs,
zoom 100 and 150, through `launchSpike` with `seed: true`, the `seedFiles` option of T043 and a `baseEnv` with a new `USERPROFILE`; the
window size first; for each frame the operation's `completed` event, then the capture with `ddagrab`, cropped to the client
area; whole-monitor frames are never stored; the spike's own stop sequence, the Phase 1 kill as fallback; `seedEvidence(...).equal`.
**Verify:** `node --check`, `node --test`. Return "deferred to the main loop at close: run lane-w11-window.mjs". **Gate:** none.

### T046 [P] — Lane script A11 (AddressSanitizer)

**Files:** new `specs/krate-demo-phase11/evidence/asan-lifecycle.mjs`, `asan-lifecycle.test.mjs`.
**Proves (when run):** SC-018.

**Failing test first:** the verdict function: one `ERROR: AddressSanitizer` line fails, a case count below the expected one fails, a red
gate fails, a changed seed fails. **Implementation:** plan §7.3 row SC-018 and PD10, model
`specs/krate-demo-phase3/evidence/asan-lifecycle.mjs`: configures `build-asan` ON with both install switches OFF, checks Release has `/Zi`, builds
`profundum_tests` (`-m:2`, `_CL_=/MP6`), runs `[presentation][lifecycle]~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]` through
`run-gate.js --share 4` with a test profile. The expected count comes from the executable's own case list. With committed work
`--base <phase base>`. Record `records/lane-a11/result.json`.
**Verify:** `node --check`, `node --test`. Return "deferred to the main loop at close: run asan-lifecycle.mjs". **Gate:** none.

### T047 [P] — Lane script O11 (the OFF tree and the fingerprints)

**Files:** new `specs/krate-demo-phase11/evidence/lane-o11-off-tree.mjs`, `lane-o11-off-tree.test.mjs`.
**Proves (when run):** SC-022 (OFF half), SC-023, SC-025 (OFF log).

**Failing test first:** the verdict function fails on a red gate, on a warning, on `KRATE_PRESENTATION_API:BOOL=ON` in the OFF tree's cache,
on a missing one of the three required cases (the case that calls `checkPresetStatePaths`, `Profundum_ProcessAllocatesNothing`,
`Profundum_CommittedPresetTreeMatches`), on a compare exit other than 0 and on a changed seed.
**Implementation:** capped build of target `profundum_tests` only in `build/windows-x64-release`, never an explicit configure (MSBuild's own
regeneration adds the option as OFF); `node tools/check-build-warnings.js` on the log; SC-022's command with `--base <phase base>` behind a test
profile; then the hidden case `Profundum_BlockRate_ReferenceFingerprint` by name in the OFF tree and in `build/krate-demo-probes`, each with
`BLOCK_RATE_FINGERPRINT_DIR` set to its own scratch folder; `node tools/compare-block-rate-fingerprints.js <off.csv> <on.csv>`. Record
`records/lane-o11/result.json`.
**Verify:** `node --check`, `node --test`. Return "deferred to the main loop at close: run lane-o11-off-tree.mjs". **Gate:** none.

---

## G5 — Building blocks [P]

Common: the failing cases exist since G4; each task replaces its own placeholders and removes the `PLACEHOLDER` marker. Public
parts are frozen (rule 7). No build here. The transport answers nothing useful before G6, so the cases stay red; the gate
proves that the group compiles without a warning and breaks nothing.

### T050 [P] — The element table, its texts, the schema

**Files:** `plugins/profundum/src/controller/presentation_schema.{h,cpp}`, `presentation_parameter_texts.h`.
**Red cases:** SC-001, SC-002, SC-003, SC-036. **Proves:** FR-009, FR-011 to FR-017.

- 147 rows, order as plan §3.2: 5 tabs, 14 sections, then each section's children in `editor.uidesc` order (counts in T034), with the
  regions of FR-014 at their place. The keys are read from `editor.uidesc`; the views with the same label and tag differ by class (DS2).
  The two DS9 sections use `UnionOfChildren`. `advanced.tab_switch` has the parent `page.advanced`, `settings.zoom` and `settings.update_check` the
  parent `page.settings`, `header.*` the parent `section.header`.
- The parameter texts: a scratch script outside the repository writes the 91 rows from `plugins/profundum/demo/metadata.json` once,
  character for character. The ADSRDisplay lists VST IDs 420 to 426.
- Own texts for the three readouts, the ADSRDisplay, the browser, sections and regions: plain, what the element is for, none of
  what FR-016 forbids. Tooltip labels and descriptions by the rule of plan §3.2. Actions are a function of the type.
- Compile-time checks where cheap: row count, unique identifiers.

### T051 [P] — Operations and test seams

**Files:** `plugins/profundum/src/controller/presentation_operations.{h,cpp}`, `presentation_test_seams.{h,cpp}`.
**Red cases:** SC-014, SC-020. **Proves:** FR-035; the counters of FR-038 and FR-040.

Plan §3.4 and §3.7: rising identifiers from `firstId`; 256 not ended; 256 kept, the oldest dropped but not its waiting event; one
private way to end, which reports to `onOperationEnded`; `isValidStatusTransition` before every change; `requestCancel` as PD6; `cancelAll` without
a waiting event; `takeUnsentTerminals` in the order of ending. The tracked mutex reports to the lock probe; the UI-thread check
asserts in a debug build unless a `ScopedExpectedUiThreadViolation` is active.

### T052 [P] — Bindings

**Files:** `plugins/profundum/src/ui/presentation_bindings.{h,cpp}`.
**Red cases:** SC-002, SC-007. **Proves:** FR-018, DS2.

Plan §3.8: one walk with its own offset and nearest label; class tests from the most derived down; exactly one match binds,
none or two leave the row unbound; strip segments by division; unions after the walk; it does not enter `PresetBrowserView`; it works
on a headless tree.

### T053 [P] — Highlight and tooltip views

**Files:** `plugins/profundum/src/ui/presentation_overlays.{h,cpp}`.
**Red cases:** SC-007, SC-011, SC-033, SC-041. **Proves:** FR-028, FR-030, FR-059 (tooltip half).

Plan §3.10: the outline `#40E0FF`, width 2, inset 1, `kAliasing`, no fill, mouse disabled; `layoutTooltip` as a pure function (padding 6,
frame 1, at most 320, below, else above, clamped at the right edge), text wrapped with `wrapDescriptionLines`
(`plugins/shared/src/ui/preset_description_layout.h:27`).

### T054 [P] — The editor facade

**Files:** `plugins/profundum/src/ui/presentation_editor.{h,cpp}`.
**Red cases:** SC-006, SC-007, SC-010, SC-011, SC-038. **Proves:** FR-023, FR-026, FR-027, FR-042 (views).

Plan §3.11 and the child order of §3.10. Every change calls `PresentationUiThreadCheck::note()`. `readState` reads the controller, the menus and the
overlay list, never a request. `refresh` lays the tooltip out again when `frameDesignRect` changed. `closePopup` covers menus and the
browser. `rebind` replaces the bindings only. The destructor removes overlays, takes the listeners off and forgets the bindings
while the frame is alive. Without a platform frame the theme is not installed and `openPopup` returns false.

### T055 [P] — The service

**Files:** `plugins/profundum/src/controller/presentation_service.{h,cpp}`.
**Red cases:** SC-015, SC-017. **Proves:** FR-007, FR-039, FR-042, FR-045, FR-046, PD14.

Plan §3.6: `invoke` checks, locks shared, checks again, calls the adapter; `stop()` in the stated order; the 10 ms timer lives from
`editorOpened` to `editorClosing`; `tickCount_` rises after each finished tick; the next operation identifier survives `stop()`; the sink cast helper
with its two reasons; a later `editorClosing` after `stop` does nothing. `presetBrowserOpening` closes an open menu.

### T056 [P] — View state

**Files:** `plugins/profundum/src/controller/presentation_view_state.h`.
**Red cases:** SC-006, SC-012. **Proves:** FR-019, FR-020.

Plan §3.3: the three inline functions. `visible` follows the parents and the selected tabs; `select` on a tab needs only its group's
parent; `elementState` gives every property the type carries and no other.

**Gate:** NATIVE. Expected reds: as after G4.

---

## G6 — The provider (sequential, one file)

All three edit `plugins/profundum/src/controller/presentation_provider.{h,cpp}`. Each may do one build and run the cases it names, singly.

### T060 — Queries, admission, records, the tick

**Files:** `presentation_provider.{h,cpp}`.
**Turns green:** SC-001, SC-002 (binding half), SC-003, SC-036. **Proves:** FR-008, FR-010, FR-033, FR-052, FR-053, PD3, PD4.

Plan §3.5 up to "Applying": the six editor-independent operations from the snapshot; the eight checks in order on the calling thread;
for `set_presentation_state` steps 1 to 6 over all changes with the property rules; a failed request is recorded and its terminal event
waits; `onEditorOpened`; the tick of §2.4 with step 1, step 6 and the skeleton of the others; the re-entry guard; `finish()` in the contract's
order (snapshot, status, state events, terminal event); a mutating call from inside the sink answers `reentrant_call`; every method
`noexcept` with one `catch (...)`; fixed error sentences with at most an element identifier. Locks in the order of §2.3, none held while
a view changes or an event is delivered.

### T061 — Actions, user changes, events

**Files:** `presentation_provider.{h,cpp}`.
**Turns green:** SC-007, SC-008, SC-011, SC-019, SC-020, SC-021, SC-033, SC-035, `view_not_bound` of SC-002.
**Proves:** FR-021 to FR-024, FR-029 to FR-032, FR-034, FR-036, FR-037, FR-041, FR-054, PD5.

`select`, `highlight`, `clear_highlight`, `show_tooltip`, `hide_tooltip`, `clear_all_highlights`, reset without a popup, `set_presentation_state` steps 7 and 8 with one result per
change; the leave sequence popup, tooltip, highlights, tab change; user-side changes by comparing compact states; timed highlights by the
seam clock; `raiseSchemaGeneration`.

### T062 — Popups, supersede, timeout, closing

**Files:** `presentation_provider.{h,cpp}`.
**Turns green:** every remaining `Profundum_Presentation*` case but `Profundum_PresentationSchemaRevision`.
**Proves:** FR-025 to FR-027, FR-042 to FR-045, FR-057, FR-058, PD6 to PD9, PD17.

`PendingOpen` and the table "Applying an open" of plan §3.5, row by row; `pending` until fully drawn; `closed_by_user`; superseding order (PD7);
two owners of one menu (PD8); cancel and deadline close the menu first; a menu opened and closed in one request; `popup_not_closed`
keeps `open: true`; the browser in the same tick; `onEditorClosing` without an event; `shutdown`. Then remove the last placeholder:
`grep -rn "PLACEHOLDER(" plugins/profundum` prints nothing.

**Gate:** NATIVE. Expected red: `Profundum_PresentationSchemaRevision` only. A presentation case above 15 s in the gate's
`shard-times.tsv` is split now.

---

## G7 — Identifier review and listing (sequential)

### T070 — The identifier review

**Files:** new `specs/krate-demo-phase11/evidence/identifier-review.md`; on a failed name also
`plugins/profundum/src/controller/presentation_schema.cpp` and the test files that spell that name.
**Proves:** FR-055, DS13. **Done by an agent that did not write the table (T050).**

1. Get the 275 identifiers from the built schema (the hidden case of correction 4, output to scratch), not from the source text.
2. Judge them against each of the eight lines of the contract's "Review checklist" (`presentation-api.md:804-824`), the area prefix of DS13
   included. Compare with the editor's captions and `MANUAL.md`, element by element where a name could be a position, a class
   or a layout group. The seventh line (a tooltip is `<parent>.tooltip`) is checked for all 128.
3. Write the record: date, reviewer "T070, not the author of the table", one row per checklist line with `passed` or `failed` and
   its reason, the names that were discussed, and the full list of 275 identifiers in a fenced block, one per line (T080 parses it).
4. A failed name is changed in the table and in the tests that use it (an identifier written in the spec is STOP AND SURFACE);
   then SC-002, SC-003 and SC-036 again, and the review updated until every verdict is `passed`.

### T071 — The listing, revision 1

**Files:** new `plugins/profundum/tests/data/presentation-schema.r1.txt`.
**Turns green:** `Profundum_PresentationSchemaRevision` (SC-004), red until now for the missing file.

Only when every verdict of T070 is `passed`: run the hidden writer case by name behind the test profile with
`PROFUNDUM_PRESENTATION_LISTING_OUT` set to a scratch file, read the whole result (275 blocks, `schemaRevision 1`, UTF-8, LF, one final newline), copy
it into place and run SC-004. The main loop commits it together with the review or after it, never before.

**Gate:** NATIVE. Expected reds: none.

---

## G8 — Follow-ups [P]

### T080 [P] — The source and document checks

**Files:** new `specs/krate-demo-phase11/evidence/phase11-sources.test.mjs`.
**Proves:** SC-030, and the source halves of SC-020 and SC-035.

One `test` per rule: every bullet of the spec's SC-030 and rules 1 to 3 of plan §7.3. Each rule is a function over text (or over a list of
file names, or a made-up history), called once on the tree and once on a seeded negative that must be reported. A rule that finds
0 files to check fails. `v1.lock.json`: no diff against the phase base; its own test runs. The history rule reads the commit that adds the
closing verdict to `compliance.md`; before it exists, only the negative and the file set are checked. Node built-ins and `git` only.
**Verify:** `node --test specs/krate-demo-phase11/evidence/phase11-sources.test.mjs`. The rules over `presentation-api.md`, `CLAUDE.md` and
`fixture_bundle_test.cpp` may be red here while T081 to T083 run beside it; the verdict is T092's. **Gate:** none of its own.

### T081 [P] — `presentation-api.md`

**Files:** `specs/krate-demo/contracts/presentation-api.md`. **Proves:** FR-047.

"Proved by": the rows of FR-047's table (FR-011, 012, 014, 018, 028, 029, 035, 036, 037, 038, 040, 043, 044, 045, 048) name their Profundum case and
the evidence (test file; SC number). Text of other phases in those rows stays. The Profundum section: 128 of the 129 tooltips are
exposed, and why the "Held at A" one is not (DS4). No rule, schema, version or changelog line changes.
**Test first:** T080's rule "each row names an existing Profundum case". **Gate:** none of its own.

### T082 [P] — `plugins/profundum/CLAUDE.md`

**Files:** `plugins/profundum/CLAUDE.md`. **Proves:** FR-050.

A short section: the option and its Windows-only, never-published status; the files; the **three** ON-only editor behaviours
(in-frame menus, DS7's default page on reopening, the in-frame right-click menu); that a changed editor element needs a table row
(SC-002 is red otherwise); that from the commit that closes Phase 11 every commit that changes the listing raises
`schemaRevision` by one and adds `presentation-schema.r<N>.txt`, and never edits an older one. The test command it names is the sharded one
behind `test-profile.mjs`.
**Test first:** T080's `CLAUDE.md` rule. **Verify:** `node tools/lint-serial-test-runs.js`. **Gate:** NATIVE (the path is under `plugins/`).

### T083 [P] — The fixture's bundle case

**Files:** `apps/krate-demo/fixture-plugin/tests/fixture_bundle_test.cpp`. **Proves:** FR-048 (run by lane B11).

Replace `KrateDemoFixture_ProfundumNotSupported` (:255) by `KrateDemoFixture_ProfundumThroughBundle`, tags `[.][krate-demo-profundum]`, and correct the header
comment (lines 6 to 8). Kept: the one-tree path guard, `loadController`, the reference-count check. New assertions: the interface is
found; version 1.0 is agreed; the schema has plugin `profundum`, revision 1, 275 elements. Its evidence line is printed as before.
Phase 3's records are not edited. The old case fails against the new bundle, which is this task's red; it is hidden, so only B11 runs it.
**Gate:** NATIVE (compiles `krate_demo_fixture_tests`).

---

## G9 — Integration (sequential, last)

### T090 — `demo-ci.yml` (written, NOT pushed)

**Files:** `.github/workflows/demo-ci.yml`. **Proves (on CI):** SC-029. **FR-049.**

Job `native-windows`, exactly plan §8.4: (1) `profundum_tests` in "Build native targets"; (2) the positive control loops over
`KrateDemoFixture.vst3` and `Profundum.vst3`, each must exit 1; (3) the step "Run Profundum editor and presentation tests" after "Run native tests",
with a redirected `APPDATA` in the runner's temporary folder, the seed, the three tag groups each with all exclusions, `--out build/gate-logs`,
`--scope all` with its `gate-all-ok` reason, and `cmp` of the seed. One `::notice` or `::error` per step.
**Verify:** `npx --yes yaml@2.6.1 valid < .github/workflows/demo-ci.yml`; `node tools/lint-gate-mirrors-ci.js`, `node tools/lint-test-scope.js`,
`node tools/lint-serial-test-runs.js`, `node tools/lint-tidy-scope.js` exit 0. No new entry in the commit gate is needed (plan §0). **Gate:** TOOLING.

### T091 — `lanes.md` and PENDING-CI

**Files:** new `specs/krate-demo-phase11/evidence/lanes.md`.

Form as `specs/krate-demo-phase10/evidence/lanes.md`: sources; one table per lane with who runs it, what comes first, the exact command, what it
does, the exit codes, the record, the SC numbers and what to do on a red.

| Lane | Command | SC | First |
|---|---|---|---|
| S11 (done in G1) | `node specs/krate-demo-phase11/evidence/lane-s11-base-shots.mjs` | SC-027, base | before the first code change |
| O11 | `node specs/krate-demo-phase11/evidence/lane-o11-off-tree.mjs` | SC-022 OFF, SC-023, SC-025 OFF | committed; nothing else running |
| A11 | `node specs/krate-demo-phase11/evidence/asan-lifecycle.mjs` | SC-018 | O11 passed; alone |
| B11 | `node specs/krate-demo-phase11/evidence/lane-b11-build.mjs` | SC-026 | committed; install switches OFF |
| W11 | `node specs/krate-demo-phase11/evidence/lane-w11-window.mjs`, then fill in `judgement.md` | SC-028 | B11 passed for HEAD; the user's unlocked desktop, notifications off, nobody at the mouse |
| U11 | `node specs/krate-demo-phase11/evidence/lane-u11-off.mjs --plugin-unloaded` | SC-027 | **the user has unloaded Profundum from every host**: this build installs into the system VST3 folder |
| CI | none: the user opens the one roadmap pull request into `main` | SC-029 | all others |

"Order and stop rule": the order of the table; a red lane stops the row, is fixed in a new commit, and only the lanes whose input
changed run again. **PENDING-CI:** SC-029 `demo-ci.yml` `native-windows` (ON build, positive control, the new step) and `ci.yml` `build-windows` (no
presentation code in `Profundum.vst3`); the OFF suite also in `ci.yml` `test-windows`. **Not needed:** authoring trial, voice files, the CPU
lane (`process()` does not change), pluginval in a gate.
**Verify:** every script named exists and passes `node --check`. **Gate:** none of its own.

### T092 — Closing checks

**Files:** new `specs/krate-demo-phase11/evidence/records/closing.md`. **Proves:** SC-024, SC-030; prepares SC-025.

From the repository root, each result quoted by its last line in `closing.md`:
1. `grep -rn "PLACEHOLDER(" plugins/profundum apps/krate-demo/fixture-plugin` prints nothing.
2. SC-024's seven lints, then `node tools/lint-odr.js`, `node tools/lint-serial-test-runs.js`, `node tools/lint-test-scope.js`, `node tools/lint-tidy-scope.js`,
   `node tools/lint-gate-mirrors-ci.js`, `node tools/wrap-test-unity.js --check dsp/tests plugins`: all exit 0; no baseline file has a diff.
3. `git diff --name-only <phase base>` with the untracked files: every path is inside rule 1. Empty for `plugins/profundum/resources/`,
   `src/processor/`, `src/parameters/`, `src/preset/`, `src/engine/`, `src/plugin_ids.h`, `tests/block_rate_baseline.txt`, `MANUAL.md`, `CHANGELOG.md`,
   `plugins/shared/`, `tests/test_helpers/`.
4. `node --test` over `phase11-sources.test.mjs` and the script tests of `specs/krate-demo-phase11/evidence/`: every rule green.
5. The clang-tidy tree sees the new files: `"C:/Program Files/CMake/bin/cmake.exe" --preset windows-ninja -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF`,
   then `node specs/krate-demo-phase3/evidence/tidy-vacuity-check.mjs --db build/windows-ninja/compile_commands.json`, and a grep that
   `presentation_provider.cpp` and `presentation_menus_test.cpp` are in that database. The closing gate runs clang-tidy itself, with
   `-Target profundum` **and** `-Target krate-demo` (`fixture_bundle_test.cpp`); not run twice.
6. "Deferred to the main loop at close": O11, A11, B11, W11, U11 with their commands; then the user's CI.

**Gate:** the closing gate: NATIVE over both test targets (its ON run is the ON half of SC-022), `lint-odr`, clang-tidy on both targets,
ORCH, TOOLING. Expected reds: none.

---

## Notes for the comply step

- Every compliance row cites a log line or a `file:line`. SC-018, SC-022 (OFF), SC-023, SC-025 (OFF log), SC-026, SC-027 and SC-028 stay
  **PENDING-LANE** until their records exist for HEAD; SC-029 is **PENDING-CI**.
- T001's three spec refinements restate plan PD8, PD16 and §7.1; they lower no bar.
- The closing commit of FR-017 is the one that adds the closing verdict to `specs/krate-demo-phase11/compliance.md`. From then on `r1` is never
  edited; until then a changed identifier goes through T070 and T071 again.
- The ON build differs from the published plugin in three editor behaviours, all guarded. A finding "menus look different" in the ON
  tree is DS5, not a defect.
