# Krate Demo Phase 17: start record (main loop; plan 0.1, FR-060, SC-037)

## Phase base: d2440f705e9e11dadb6423f4b6612d58d67546fa

Taken last, after Phase 16 was closed and committed (`54852d58b`), Phase 25's documents (`49a544f4e`) and the correction of the
test-scope hook (`766d9eddb`). No file under `plugins/`, `dsp/`, `cmake/`, `extern/`, `apps/krate-demo/host/` and not the root
`CMakeLists.txt` was touched for this phase before this record.

## The seven checks

| # | Check | Answer | Command or file |
|---|---|---|---|
| 1 | V16 passed | yes, `lane-v16: PASS 6/6 checks`, 2026-12-26. The voice files are AI-generated and came from the user | `specs/krate-demo-phase16/evidence/records/lane-v16-profundum/record.json`; Status row of the lane in `specs/krate-demo-phase16/evidence/lanes.md` |
| 2 | A16 passed | yes, `lane-a16: PASS 25/25 checks`, run again now | `node specs/krate-demo-phase16/evidence/acceptance.mjs specs/krate-demo-phase16/evidence/acceptance-profundum.json --judge` |
| 3 | A16 ran on the present build | yes: A16 at `9dcc58d6e`, B16 at `83653fb31`; the path list is empty for both | `git diff --name-only <commit>..HEAD -- plugins dsp cmake extern apps/krate-demo/host CMakeLists.txt` |
| 4 | U16 passed | yes, `pass: true`, six times "yes", the user's own answers | `specs/krate-demo-phase16/evidence/records/lane-u16-profundum/record.json` |
| 5 | That work is committed | yes: `git status --porcelain -- specs/krate-demo-phase16 specs/krate-demo` prints nothing | commits `9dcc58d6e`, `580d0a95f`, `fadc9764b`, `54852d58b` |
| 6 | The phase base | the line above | `git rev-parse HEAD` |
| 7 | The base figures | below | plan 7.6 |

No early start: Phase 16 is closed, so no request of the user is needed and lane B16 does not run again.

## Uncommitted files at the start

`git status --porcelain` lists only `specs/krate-demo-phase17/evidence/`, the files of T001 to T003 and this record. `macos.txt` and
the rejected `demo.json` of Phase 16's trial, which tasks.md names, no longer exist: the user allowed the deletion of the second on
2026-12-26, and the user deleted the first (confirmed on 2026-12-26).

## The test-scope hook

T001 and T002 first came back blocked: `tools/hooks/guard-test-scope.js` refused `node --test` while only files under `specs/` had
changed. The user chose "Fix the hook narrowly" on 2026-12-26 (`766d9eddb`): `node --test` on named `specs/**/*.test.mjs` files may
run when an `.mjs` file under `specs/` changed; everything else stays blocked. Then
`node --test specs/krate-demo-phase17/evidence/test-profile.test.mjs specs/krate-demo-phase17/evidence/lane-common.test.mjs`:
42 tests, 42 pass, 0 fail; `line-count.test.mjs`: 11 tests, 0 fail. The red run against an empty module was not taken; the seeded
negatives in the files (a changed or removed seed, a refused path, an unreadable process list) are the proof that they can fail.

## Base figures (SC-005, plan 7.6)

The executables: a capped build of the three targets on 2026-12-26 at `49a544f4e`, exit 0, `check-build-warnings: OK`.
`seraphis_tests` and `shared_tests` were linked again. `profundum_tests` was up to date for MSBuild (file time 2026-12-25 12:51:46).

- `<ref>` for the hook: `4cad4971a083b67da9f5f444efb91d2b7320808e`, by the rule of plan 7.6 (the last commit before the file time of the oldest of the three).
- `git diff --name-only b010e829d`: 780 files, 54 of them under `plugins/`, `dsp/`, `cmake/`, `extern/`, `tests/` or a
  `CMakeLists.txt`:

  - `cmake/KrateTestPch.cmake`
  - `plugins/profundum/src/ui/presentation_editor.cpp`
  - `plugins/profundum/src/ui/presentation_menus.cpp`
  - `plugins/profundum/tests/unit/presentation/presentation_tabs_test.cpp`
  - `plugins/profundum/tests/unit/presentation/presentation_tooltip_test.cpp`
  - `plugins/seraphis/CLAUDE.md`
  - `plugins/seraphis/CMakeLists.txt`
  - `plugins/seraphis/src/controller/controller.cpp`
  - `plugins/seraphis/src/controller/controller.h`
  - `plugins/seraphis/src/controller/presentation_operations.cpp`
  - `plugins/seraphis/src/controller/presentation_operations.h`
  - `plugins/seraphis/src/controller/presentation_parameter_texts.h`
  - `plugins/seraphis/src/controller/presentation_provider.cpp`
  - `plugins/seraphis/src/controller/presentation_provider.h`
  - `plugins/seraphis/src/controller/presentation_schema.cpp`
  - `plugins/seraphis/src/controller/presentation_schema.h`
  - `plugins/seraphis/src/controller/presentation_service.cpp`
  - `plugins/seraphis/src/controller/presentation_service.h`
  - `plugins/seraphis/src/controller/presentation_test_seams.cpp`
  - `plugins/seraphis/src/controller/presentation_test_seams.h`
  - `plugins/seraphis/src/controller/presentation_view_state.h`
  - `plugins/seraphis/src/ui/presentation_bindings.cpp`
  - `plugins/seraphis/src/ui/presentation_bindings.h`
  - `plugins/seraphis/src/ui/presentation_editor.cpp`
  - `plugins/seraphis/src/ui/presentation_editor.h`
  - `plugins/seraphis/src/ui/presentation_menus.cpp`
  - `plugins/seraphis/src/ui/presentation_menus.h`
  - `plugins/seraphis/src/ui/presentation_overlays.cpp`
  - `plugins/seraphis/src/ui/presentation_overlays.h`
  - `plugins/seraphis/tests/CMakeLists.txt`
  - `plugins/seraphis/tests/data/presentation-schema.r1.txt`
  - `plugins/seraphis/tests/unit/controller/custom_view_test.cpp`
  - `plugins/seraphis/tests/unit/presentation/presentation_conformance_checks.cpp`
  - `plugins/seraphis/tests/unit/presentation/presentation_conformance_checks.h`
  - `plugins/seraphis/tests/unit/presentation/presentation_errors_test.cpp`
  - `plugins/seraphis/tests/unit/presentation/presentation_highlight_test.cpp`
  - `plugins/seraphis/tests/unit/presentation/presentation_lifecycle_test.cpp`
  - `plugins/seraphis/tests/unit/presentation/presentation_menus_test.cpp`
  - `plugins/seraphis/tests/unit/presentation/presentation_oracle.cpp`
  - `plugins/seraphis/tests/unit/presentation/presentation_oracle.h`
  - `plugins/seraphis/tests/unit/presentation/presentation_panel_test.cpp`
  - `plugins/seraphis/tests/unit/presentation/presentation_popup_test.cpp`
  - `plugins/seraphis/tests/unit/presentation/presentation_schema_test.cpp`
  - `plugins/seraphis/tests/unit/presentation/presentation_session.cpp`
  - `plugins/seraphis/tests/unit/presentation/presentation_session.h`
  - `plugins/seraphis/tests/unit/presentation/presentation_state_test.cpp`
  - `plugins/seraphis/tests/unit/presentation/presentation_tabs_test.cpp`
  - `plugins/seraphis/tests/unit/presentation/presentation_test_access.cpp`
  - `plugins/seraphis/tests/unit/presentation/presentation_test_access.h`
  - `plugins/seraphis/tests/unit/presentation/presentation_test_window.cpp`
  - `plugins/seraphis/tests/unit/presentation/presentation_test_window.h`
  - `plugins/seraphis/tests/unit/presentation/presentation_threads_test.cpp`
  - `plugins/seraphis/tests/unit/presentation/presentation_tooltip_test.cpp`
  - `plugins/seraphis/tests/unit/presentation/presentation_two_editors_test.cpp`

Command, on one line, twice, alone:

```
node specs/krate-demo-phase17/evidence/test-profile.mjs node tools/run-gate.js --bin build/krate-demo-probes/bin/Release --scope all --share 4 --out F:/tmp/krate-demo-phase17/gate-766d9eddb-<n> --case-times F:/tmp/krate-demo-phase17/cases-766d9eddb-<n>.tsv --filter '[presentation]~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' profundum_tests seraphis_tests shared_tests
```

| Run | Result | Largest shard time | Counts |
|---|---|---|---|
| 1 | GATE GREEN, 49 + 52 + 26 cases | 21.4 s (`seraphis_tests`, shard 1) | no |
| 2 | GATE GREEN, 49 + 52 + 26 cases | 21.3 s (`seraphis_tests`, shard 1) | **yes, the smaller one** |

**The limit of SC-005 is 21.3 s.** Kept: `base-shard-times-1.tsv`, `base-shard-times-2.tsv`, `base-case-times-1.tsv` and
`base-case-times-2.tsv` beside this file.

The list of cases before the change: `cases-before.txt` (`--list-tests "[presentation]"`: 49 cases in `profundum_tests`, 52 in
`seraphis_tests`).

## Line counts at the base (FR-018)

`node specs/krate-demo-phase17/evidence/line-count.mjs --ref 766d9eddb`: `LINE COUNT PASSED: 0 problem(s) among the declarations, 153 line(s) of machinery (not fatal with --ref)`

|  | Declarations | The rest | Total | Before: declarations / rest / total | Target |
|---|---|---|---|---|---|
| Profundum | 955 | 3,656 | 4,611 | 955 / 3,656 / 4,611 | rest at most 842, needs a reason |
| Seraphis | 846 | 3,984 | 4,830 | 846 / 3,984 / 4,830 | rest at most 917, needs a reason |
| Helper |  |  | 0 | 0 |  |
| All three |  |  | 9,441 | 9,441 | total fewer than 9,441 |
