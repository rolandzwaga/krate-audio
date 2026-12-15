# Krate Demo Phase 2: lanes that need the user, the PENDING-CI list, and the close-out evidence index

- **Task:** T063 (`specs/krate-demo-phase2/tasks.md`, "T063"). **Date:** 2026-12-15.
- **Sources:** spec "Lanes that need the user" (`spec.md:1260-1276`), plan §10 (`plan.md:1129-1137`), SC-010 to
  SC-012 and SC-017 (`spec.md:1197-1202`, `:1230-1234`).
- No agent runs a lane below, except lane T: since `6cba26e9` ("the phase gate runs clang-tidy itself") clang-tidy is
  agent-run. Each lane closes when its record exists.

## Lane T: clang-tidy on the changed files

| Field | Value |
|---|---|
| SC | SC-017 |
| Why it needs the user | It no longer does: `6cba26e9` took clang-tidy out of the forbidden-lane lists, and the phase gate runs it on the changed files. It is a heavy job, so it still runs alone (one heavy job at a time). |
| What the runner does first | 1. Confirms that no build, gate or other heavy job is running. 2. Opens a VS Developer Command Prompt (or a shell with the MSVC environment): the `windows-ninja` preset uses Ninja with MSVC (`CMakePresets.json:50`; `lane-t-tidy.js:6-7`). |
| Exact command | `node specs/krate-demo-phase2/evidence/lane-t-tidy.js` |
| What it runs | Three steps, stopping at the first failure (`lane-t-tidy.js:9-18`): (1) `"C:/Program Files/CMake/bin/cmake.exe" --preset windows-ninja`, so `compile_commands.json` holds the two new TUs; (2) reads `build/windows-ninja/compile_commands.json` and fails, naming the TU, if `plugins/shared/tests/test_presentation_contract.cpp` or `plugins/shared/tests/presentation_contract_isolation.cpp` has no entry; (3) `pwsh -NoProfile -File tools/run-clang-tidy.ps1 -Target shared -BuildDir build/windows-ninja -Jobs 4 -Base dec15f20` (changed-files scope against the phase base, no `-Full`). |
| Record | `specs/krate-demo-phase2/evidence/records/tidy.md` (the script writes it on a failure too, naming the failed step) |
| Pass | Both TUs are in the analysed list, and the summary reports 0 warnings. An empty list, a "Nothing changed ... 0 files to analyze" summary, or a `skip ... not in compile_commands.json` note for either TU is a fail (`spec.md:1230-1234`). |
| Status | PASS. Agent-run 2026-12-15T20:08:38Z at `6cba26e9` (`records/tidy.md`): analysed `presentation_contract_isolation.cpp`, `test_block_slicer.cpp` and `test_presentation_contract.cpp`; `Files analyzed: 3`, `Errors: 0`, `Warnings: 0`. The user's earlier run found 44 warnings; they were fixed before this run. |

## Lane CI: the three operating systems

| Field | Value |
|---|---|
| SC | SC-010 (Linux, GCC), SC-011 (macOS, Apple clang, fast-math), SC-012 (Windows, MSVC 2022) |
| Why it needs the user | Only the user triggers CI, commits or pushes. `ci.yml` does not run on a feature-branch push; it runs on the pull request into `main` (`spec.md:1097`). |
| What the user does first | Commits the phase, pushes `feat/krate-demo` and opens a pull request into `main`. The `apps/krate-demo/contracts/presentation/**` path (`ci.yml:10`, `:21`, and the `shared` area filter at `:102`) and the `plugins/**` path trigger `ci.yml`. The `ci.yml` change itself sets the `infra` area (`ci.yml:121-126`), so every target builds once. |
| Jobs | `build-windows` (`ci.yml:471`), `build-macos` (`:816`), `build-linux` (`:1343`), `test-windows` (`:1666`), `test-macos` (`:1706`), `test-linux` (`:1743`) |
| Record | The job log lines, quoted in `specs/krate-demo-phase2/compliance.md` (one row per SC) |
| Status | Not run: CI runs only on the roadmap-wide pull request into `main`. The rows wait in `compliance.md` as pending-ci. |

## Lanes this phase does not need, and why

From `spec.md:1270-1276` and `plan.md:1136-1137`:

- **A build of a plugin bundle target, pluginval at strictness 5, `tools/gen-screenshots.js`:** no plugin changes
  (FR-080). `shared_tests` installs nothing and links no plugin.
- **A real-window recording, an authoring trial with an LLM, voice files:** nothing is replayed or recorded in this
  phase.
- **The CPU lane:** no timing case, and no `process()` change.
- **A WSL build:** no native target is Linux-only. `tools/check-portability.js` (a WSL `g++ -fsyntax-only` pass,
  agent-run: `records/check-portability.md`) and CI's `build-linux` cover GCC.

## PENDING-CI list

Each SC below closes as PENDING-CI with the job and the assertion that proves it.

| SC | Job(s) | Assertion that proves it |
|---|---|---|
| SC-010 (Linux, GCC) | `build-linux`, `test-linux` | The "Compiler warning check" step (`ci.yml:1459`) is green on a log that compiled `presentation_contract_isolation.cpp` and `test_presentation_contract.cpp`; the shard logs list all 13 `[presentation]` cases as passed. |
| SC-011 (macOS, Apple clang, fast-math) | `build-macos`, `test-macos` | The same two assertions; warning step `ci.yml:929`. |
| SC-012 (Windows, MSVC 2022) | `build-windows`, `test-windows` | The same two assertions; warning step `ci.yml:621`. |
| (none: DS10) | The wire test has no CI job in this phase | Phase 4's `demo-ci.yml` carries it. The agent run of T062 is its record (`records/wire-test.md`, section 4). |

The 13 `[presentation]` cases, from `plugins/shared/tests/test_presentation_contract.cpp:447-1507`:
`Presentation_IdentifierGrammar`, `Presentation_SizeBounds`, `Presentation_SchemaDocumentRules`,
`Presentation_VersionNegotiation`, `Presentation_OperationStatusMachine`, `Presentation_TypeActionTable`,
`Presentation_NameTables`, `Presentation_ErrorDispositions`, `Presentation_ErrorPrecedence`,
`Presentation_TooltipParent`, `Presentation_HelpersAllocateNothing`, `Presentation_ContractMatchesWireSchema`,
`Presentation_ContractComparisonDetectsMismatch`.

## Close-out evidence index

One row per row of the tasks.md "Coverage map". Every record and test named here was found on disk on 2026-12-15 by
T063 (`find specs/krate-demo-phase2/evidence -type f`; `grep -n TEST_CASE` over the test TU; `grep -n "^test("` over
`presentation-wire.test.mjs`). "Wire test" means `apps/krate-demo/contracts/presentation/presentation-wire.test.mjs`,
GREEN 20 of 20 at the close (`records/wire-test.md`). "Gate" means the FR-065 run, `GATE GREEN shared_tests cases=13
assertions=1374` (`records/native-close.md` step 3).

| Requirement | Evidence on disk | Status |
|---|---|---|
| FR-001, SC-001, SC-018, SC-021 | Wire test `document: title, status line and sections in order` (`:573`), `document: section phrases` (`:582`), `document: operations table` (`:607`), `document: errors and check-step tables` (`:615`), `document: initial-state table` (`:626`), `document: wire-form table matches the directory` (`:646`), `document: proved-by table` (`:654`); `records/wire-test.md` | Evidenced |
| FR-002, FR-063, SC-004 | `Presentation_IdentifierGrammar` (`test_presentation_contract.cpp:447`), gate shard 0; wire test `identifiers: pattern verdicts` (`:324`) | Evidenced |
| FR-003, FR-004 | Wire test `document: section phrases` (`:582`) | Evidenced |
| FR-005 to FR-009, DS8 | `Presentation_TypeActionTable` (`:1108`), `Presentation_TooltipParent` (`:1268`), `Presentation_SchemaDocumentRules` (`:843`); wire tests `addendum: ...` (`:221`, `:244`, `:307`) and `conditionals: ...` (`:692`) | Evidenced |
| FR-010 to FR-019, FR-093 | Wire test `valid fixtures: 29 documents validate and each mutation is rejected` (`:402`); `document: operations table` (`:607`) | Evidenced |
| FR-013, DS3, PD19 | `Presentation_VersionNegotiation` (`:1012`); wire test `document: section phrases` | Evidenced |
| FR-020, FR-021, FR-028 | Wire test `conditionals: ...` (event rules); `document:` subtests | Evidenced |
| FR-022, FR-024, FR-062 | Isolation OBJECT build (`records/native-close.md` step 2, 0 warnings); wire tests `header: includes, members, head comment and thread comments` (`:357`) and `teeth: planted inputs are reported` (`:492`) | Evidenced |
| FR-023, FR-025, FR-027 | `Presentation_NameTables` (`:1157`), `Presentation_ContractMatchesWireSchema` (`:1494`); `records/odr-search.md` (FR-023 UUID, FR-025) | Evidenced |
| FR-026, FR-050, FR-060 | `Presentation_SizeBounds` (`:488`), `Presentation_HelpersAllocateNothing` (`:1290`), `Presentation_ErrorPrecedence` (`:1224`) | Evidenced |
| FR-029, FR-030, FR-047, FR-048 | `Presentation_ErrorPrecedence`, `Presentation_OperationStatusMachine` (`:1074`), `Presentation_ErrorDispositions` (`:1199`); wire test `document: errors and check-step tables` | Evidenced |
| FR-031 to FR-046, FR-049 | Wire tests `document: section phrases`, `document: proved-by table` | Evidenced (document only; behaviour proved by later phases per the "Proved by" table) |
| FR-041, SC-009 | `records/sc009-name-uniqueness.md`: 41 of 41 names, verdict GREEN; `lint-audio-thread-allocations` OK, baseline unchanged | Evidenced |
| FR-051 to FR-053 | Wire tests `schemas: no forbidden property name` (`:348`), `header: ...`, `teeth: ...`, `document: ...` | Evidenced |
| FR-055, FR-056, FR-061, SC-013 | `records/wire-test.md` (GREEN 20 of 20); `records/sc013-missing-ajv.md` (PASS, exit 1, the FR-061 message) | Evidenced |
| FR-057, SC-014 | `records/sc014-package.md`, close-time result PASS | Evidenced |
| FR-064, SC-003 | `Presentation_ContractMatchesWireSchema` (`:1494`), `Presentation_ContractComparisonDetectsMismatch` (`:1507`), gate shards 11 and 12 | Evidenced |
| FR-065, FR-066, SC-019 | `records/native-close.md` (FR-065 gate GREEN), `records/sc019-scope-all.md` (`scope: all (every case of the filter)`, GATE GREEN, 13 cases) | Evidenced |
| FR-067 | **No record on disk.** The coverage map's proof is `git diff --numstat`, the YAML check and the two workflow lints, which T060 quotes in its own return (tasks.md T060 "Verify"), not in a file under `evidence/records/`. T063 read `git diff --numstat -- .github/workflows/ci.yml` = `3 0` and the three added lines at `ci.yml:10`, `:21`, `:102`. `node tools/lint-workflow-triggers.js` and `node tools/lint-gate-mirrors-ci.js` have no on-disk record. | **Reported: lint proof not on disk** |
| FR-068, SC-006 | `records/check-portability.md` (both TUs `OK`, exit 0); `records/native-close.md` step 2 (`check-build-warnings: OK`) | Evidenced (Windows and WSL GCC syntax; full OS evidence is SC-010 to SC-012) |
| FR-080 to FR-082, SC-015 | `records/sc015-scope.md`; `records/no-ai-no-network.md` (PASS) | **SC-015 recorded as FAIL** (see "Gaps" below); FR-082 evidenced |
| FR-090 to FR-092, SC-002 | Wire test `document: R11 section` (`:678`); `records/sc002-r11-grep.md` (verdict PASS, every count equal) | Evidenced |
| SC-005 | Gate shards 1 to 10 (`records/native-close.md` step 3); the `noexcept` `static_assert`s compiled with 0 warnings (same record, step 2) | Evidenced |
| SC-007 | Wire test `teeth: ...`; `records/sc007-isolation-plant.md` (exit 1, the `fatal error` line, PASS) | Evidenced |
| SC-008 | `records/native-close.md` step 6: `lint-odr: OK`, exit 0 | Evidenced |
| SC-010 to SC-012 | Lane CI (above) | PENDING-CI |
| SC-016 | `records/odr-search.md`, including "Close-out (T062, SC-016)" | Evidenced |
| SC-017 | Lane T (above); `records/tidy.md` (PASS: 3 files, 0 warnings, at `6cba26e9`) | Evidenced |
| SC-020 | `Presentation_ErrorPrecedence`, `Presentation_TooltipParent`; wire tests `conditionals: ...` and `document: ...` | Evidenced |
| PD17 | `records/pd17-ascii.md` (PASS, 3 files) | Evidenced |
| PD18 | Wire test `teeth: planted inputs are reported` (the CRLF case) | Evidenced |

### Gaps (reported, not marked)

1. **SC-015 is FAIL** in `records/sc015-scope.md` ("Verdict: FAIL, 2 paths outside the list"):
   - `plugins/shared/tests/test_block_slicer.cpp`: an uncommitted working-tree change that no phase 2 task names
     (also in `records/native-close.md` step 1, where `header-consumers.js` printed `CONSUMERS OUTSIDE [presentation]:
     shared_tests` because of it instead of `none`).
   - `specs/INDEX.md`: committed in `a503386c`, a generated index refreshed in the phase 2 docs commit.
   - The main loop or the user decides whether either path belongs to this change set. If
     `test_block_slicer.cpp` does, its `[block-slicer]` cases need a gate run (`records/native-close.md:23-25`).
2. **FR-067 has no on-disk record** of `lint-workflow-triggers.js`, `lint-gate-mirrors-ci.js` or the YAML check.
   The `ci.yml` diff itself is on disk (`3 0`). The proof is either T060's returned quotes copied into
   `compliance.md`, or a record that a later step writes.
3. **SC-010 to SC-012** wait for lane CI. (SC-017 is closed: lane T PASS, `records/tidy.md`.)
