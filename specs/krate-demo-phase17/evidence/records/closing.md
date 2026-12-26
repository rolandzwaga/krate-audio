# Krate Demo Phase 17: closing record (T144)

Task: `specs/krate-demo-phase17/tasks.md` T144. Covers the local checks of SC-002, SC-009, SC-020, SC-023, SC-027 and SC-033 and the
database half of SC-028's clang-tidy check.

- Date: 2026-12-26, 18:48 to 18:55.
- Phase base: `766d9eddb97e0118595ad98303daa044806a3430` (`records/start.md`). HEAD: `4ee02932418415f0d0b23b2e522cdafbf4225248`. The
  phase's code is uncommitted, so every result is about the working tree.
- Commands ran from the repository root unless a row names `apps/krate-demo`. Logs: `F:/tmp/gate/p17-t144/`.
- This task built no C++, ran no Catch2 case and no clang-tidy, and changed no source file.

**Result: one check is red.** `npm test` has 1 failed test of 4895: the probe check `no-input-injection` finds a direct
`onMouseDown` call in the fixture's new test support (section 5). It is **open**, for the closing gate's fixer or a ruling. Everything
else is green.

**Closed by the closing gate's fixer, 2026-12-26, after this record:** neither the check nor its exemptions changed. The fixture's
buttons are now VSTGUI controls whose `valueChanged()` is the click. Their own mouse handler calls it, and so does `selectTabAsUser`, as
the hooks of both products do with their strips. So FR-026's "direct call on the live view" holds without an input event. `npm test`
afterwards: `Test Files  245 passed (245)`, `Tests  4895 passed (4895)`. Sections 1 to 6 below are the state before that fix.

## 1. Placeholders and the unity check

| Command | Last line | Exit |
|---|---|---|
| `git grep -n "PLACEHOLDER(" -- plugins tests apps/krate-demo` | (no output) | 1, no match |
| the same text searched in the untracked files of those folders, which `git grep` leaves out | (no output) | no match |
| `node tools/wrap-test-unity.js --check plugins` | `unwrapped but wrappable 0, already wrapped 745, left alone 42, wrongly wrapped 0` | 0 |

## 2. Lints

SC-027's ten:

| Command | Last line | Exit |
|---|---|---|
| `node tools/lint-presentation-api-guard.js` | `lint-presentation-api-guard: OK - 920 files, no KRATE_PRESENTATION_API outside controller or editor code` | 0 |
| `node tools/lint-plugin-editor-baseline.js` | `lint-plugin-editor-baseline: OK - 9 plugins carry the update check, the version label and the editor zoom` | 0 |
| `node tools/lint-plugin-state-paths.js` | `lint-plugin-state-paths: OK - 9 plugins, 0 baseline entries left` | 0 |
| `node tools/lint-audio-thread-allocations.js` | `lint-audio-thread-allocations: OK - 0 hit(s), all in the baseline` | 0 |
| `node tools/lint-process-allocation-probe.js` | `lint-process-allocation-probe: OK - 9 plugins` | 0 |
| `node tools/lint-block-rate-probe.js` | `lint-block-rate-probe: OK - 9 plugins` | 0 |
| `node tools/lint-option-menu-popup.js` | `lint-option-menu-popup: OK - 633 files, every option menu popup takes a callback` | 0 |
| `node tools/lint-odr.js` | `lint-odr: OK — 1211 definitions scanned, no cross-file name collisions.` | 0 |
| `node tools/lint-demo-no-ai.js` | `lint-demo-no-ai: OK (2078 files)` | 0 |
| `node tools/lint-serial-test-runs.js` | `lint-serial-test-runs: clean (76 files)` | 0 |

The others:

| Command | Last line | Exit |
|---|---|---|
| `node tools/lint-plugin-presentation.js --self-test` | `lint-plugin-presentation --self-test: OK - 35 cases` | 0 |
| `node tools/lint-plugin-presentation.js` | `lint-plugin-presentation: OK (9 plugins, 7 listed)` | 0 |
| `node tools/lint-demo-plugin-names.js --self-test` | `lint-demo-plugin-names self-test: 30 cases OK` | 0 |
| `node tools/lint-demo-plugin-names.js` | `lint-demo-plugin-names: OK (327 files, 9 plugin names, 528 element identifiers)` | 0 |
| `node tools/lint-gate-mirrors-ci.js` | `lint-gate-mirrors-ci: OK (74 workflow checks, all mirrored)` | 0 |
| `node tools/lint-test-scope.js` | `lint-test-scope: OK` | 0 |
| `node tools/lint-tidy-scope.js` | `lint-tidy-scope: OK` | 0 |

Baselines: `git diff --stat <phase base>` over the 23 tracked files that match `*baseline*` in `tools/`, `plugins/`, `dsp/` and `apps/`
prints nothing. The only baseline file in `git status` is this phase's new `tools/lint-plugin-presentation-baseline.json`.

## 3. Evidence and wire tests

| Command | Result | Exit |
|---|---|---|
| `node --test "specs/krate-demo-phase17/evidence/*.test.mjs"`, first run, 18:49 | tests 202, pass 201, **fail 1** | 1 |
| the same, second run, 18:54 | tests 202, pass 202, fail 0, skipped 0 | 0 |
| `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"` | tests 67, pass 67, fail 0, skipped 0 | 0 |

**Why the first run was red.** Rule 8 of `phase17-sources.test.mjs` reported three paths outside rule 1:
`apps/krate-demo/fixture-plugin/src/fixture_provider.h`, `apps/krate-demo/host/tests/settings_test.cpp` and `tools/lint-odr.js`. This
task did not change the rule. Between the two runs `tasks.md` (18:50:57) and `phase17-sources.test.mjs` (18:52:26) were edited outside
this task: `tasks.md`, precondition 2, now holds "Added to rule 1 on 2026-12-26 (main loop)" with the three paths and a reason for
each. The second run is green because the fence got wider, not because a file was put back.

These tests prove the logic of the lane scripts, not the lanes.

## 4. Line count (SC-009)

`node specs/krate-demo-phase17/evidence/line-count.mjs --base 766d9eddb97e0118595ad98303daa044806a3430`, exit 0, last line:
`LINE COUNT PASSED: 0 problem(s) among the declarations, 0 line(s) of machinery`

|  | Declarations | The rest | Total | Before: declarations / rest / total | Target |
|---|---|---|---|---|---|
| Profundum | 922 | 305 | 1,227 | 955 / 3,656 / 4,611 | rest at most 842 |
| Seraphis | 841 | 302 | 1,143 | 846 / 3,984 / 4,830 | rest at most 917 |
| Helper |  |  | 4,670 | 0 |  |
| All three |  |  | 7,040 | 9,441 | total fewer than 9,441 |

Every figure is the one in `compliance-statements.md`.

## 5. Orchestrator, from `apps/krate-demo`

| Command | Result | Exit |
|---|---|---|
| `npm run typecheck` | no finding | 0 |
| `npm run lint` | no finding | 0 |
| `npm test` | `Test Files  1 failed \| 244 passed (245)`, `Tests  1 failed \| 4894 passed (4895)`, 167 s | **1** |
| the host command of plan 7.1, `metadata-fixture.test.ts` only | `Test Files  1 passed (1)`, `Tests  5 passed (5)` | 0 |

**The red: `tests/unit/probe-checks.test.ts`, "finds nothing in the tree, and reads the Phase 12 roots".** It runs
`node apps/krate-demo/probes/checks/no-input-injection.mjs`, which run by itself also exits 1:

```
apps/krate-demo/fixture-plugin/tests/fixture_conformance_support.cpp:362: vstgui-view-event-call
no-input-injection: 1 hit(s)
```

- The line is the fixture's `selectTabAsUser`: `found->view->onMouseDown(where, ...)`. The file is new in this phase.
- The check has scanned all of `apps/krate-demo/fixture-plugin` since Phase 3 and forbids a member call of `onMouseDown`
  (pattern `vstgui-view-event-call`). The spec asks for just such a call: "A change of tab as a user makes it, by a direct call on the live
  view" (`spec.md:334`, FR-026). So a rule of an earlier phase and this phase's spec disagree on this line.
- The calls of the same kind in the plugins' tests are not reported, because the check does not read `plugins/<plugin>/tests`.
- **Ways out, not chosen here:** (a) the hook reaches the tab button's own click handler through a test seam of the fixture, with no
  event call; (b) a one-file, one-pattern entry in the check's `EXEMPTIONS`. (b) weakens a check of an earlier phase and changes
  `apps/krate-demo/probes/`, which is outside rule 1, so it needs a ruling. Rewriting the call only so that the pattern misses it is not a
  fix.
- After the fix: `npm test` again, and the fixture's conformance cases, because the file is C++.

## 6. The clang-tidy tree sees the new files (SC-028, database half)

| Command | Last line | Exit |
|---|---|---|
| `"C:/Program Files/CMake/bin/cmake.exe" --preset windows-ninja -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF` | `-- Build files have been written to: F:/projects/iterum/build/windows-ninja` | 0 |
| `node specs/krate-demo-phase3/evidence/tidy-vacuity-check.mjs --db build/windows-ninja/compile_commands.json` | `plugins/shared/src/presentation/vst3/presentation_transport.cpp: present`, after `PASS` and `2393 entries; 338 with KRATE_PRESENTATION_API=1` | 0 |

- `CMakeCache.txt` afterwards: `KRATE_PRESENTATION_API` ON, `VSTWORK_COPY_TO_VST3_FOLDER` OFF, `VSTWORK_INSTALL_PRESETS` OFF.
- Every `.cpp` that is new or changed since the phase base has an entry with `KRATE_PRESENTATION_API=1`: 65 files, 0 missing. 27 of them
  are new, and none of the 27 was in the database before: the ten helper sources, both `presentation_adapter.cpp`, and 15 test files
  (4 in `plugins/shared/tests`, 2 of Profundum, 1 of Seraphis, 8 of the fixture).
- The configure log has two CMake messages, both from third-party code (`_deps/highway-src`, `_deps/pffft-src`).

**clang-tidy itself did not run in this task.** It has run since, first in the closing gate and again after the last change of a C++ file in
the compliance round: 0 errors and 0 warnings for all four targets, with 14, 18, 20 and 16 files. The record is `tidy.md`. The commands:

```
./tools/run-clang-tidy.ps1 -Target shared -Base 766d9eddb97e0118595ad98303daa044806a3430 -BuildDir build/windows-ninja -Jobs 4
./tools/run-clang-tidy.ps1 -Target profundum -Base 766d9eddb97e0118595ad98303daa044806a3430 -BuildDir build/windows-ninja -Jobs 4
./tools/run-clang-tidy.ps1 -Target seraphis -Base 766d9eddb97e0118595ad98303daa044806a3430 -BuildDir build/windows-ninja -Jobs 4
./tools/run-clang-tidy.ps1 -Target krate-demo -Base 766d9eddb97e0118595ad98303daa044806a3430 -BuildDir build/windows-ninja -Jobs 4
```

## 7. Deferred to the main loop at close

None has run. `evidence/lanes.md` holds the preconditions, the records and what a red means. The code is committed first, with `phase 17`
in the subject, and there is no commit from the start of O17 to the end of W17.

1. **O17** (SC-010, SC-024, SC-025, SC-028's warnings): `node specs/krate-demo-phase17/evidence/off-tree.mjs`
2. **S17** (SC-005, SC-006, SC-012): the four gate commands in `lanes.md`, "Lane S17", steps 1 to 4, then
   `node specs/krate-demo-phase17/evidence/vocabulary.mjs specs/krate-demo-phase17/evidence/records/suites/gate-plugins.txt specs/krate-demo-phase17/evidence/records/suites/gate-fixture.txt`
3. **A17** (SC-016): `node specs/krate-demo-phase17/evidence/lane-a17-asan.mjs`
4. **B17** (SC-029), after A17 passed for HEAD: `node specs/krate-demo-phase17/evidence/lane-b17-build.mjs`
5. **W17** (SC-030, SC-033's window half), after B17 passed for HEAD, on the desktop the user has prepared and agreed to:
   - `node specs/krate-demo-phase17/evidence/lane-w17.mjs --check`
   - `node specs/krate-demo-phase17/evidence/lane-w17.mjs --fixture`
   - `node specs/krate-demo-phase11/evidence/lane-b11-build.mjs`
   - `node specs/krate-demo-phase11/evidence/lane-w11-window.mjs`
   - `node specs/krate-demo-phase13/evidence/lane-b13-build.mjs`
   - `node specs/krate-demo-phase13/evidence/lane-w13-window.mjs`
   - open all 66 PNG files and answer both `judgement.md` files
   - `node specs/krate-demo-phase13/evidence/lane-w13-window.mjs --judge`
   - `node specs/krate-demo-phase17/evidence/lane-w17.mjs --judge`
6. **CI** (SC-031): no command. The user opens the one roadmap pull request.

Once `compliance.md` exists, and after every rewrite of it: `node --test specs/krate-demo-phase17/evidence/phase17-sources.test.mjs`.

**Scratch.** No task folder is left under `F:/tmp/krate-demo-phase17/`. What is there belongs to the main loop's base runs:
`gate-766d9eddb-1`, `gate-766d9eddb-2`, `cases-766d9eddb-1.tsv` and `cases-766d9eddb-2.tsv`.
