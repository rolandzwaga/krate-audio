# Krate Demo Phase 25: closing checks (T083)

2026-12-27, 16:08 to 16:22. HEAD `b632cafa23a9ac1c6a50e31379fe8c30faa1e390` (the phase base), with the uncommitted work of groups G1
to G9 in the working tree.

**Result: green.** T083's own run found 8 clang-tidy warnings and one "Skipping" line. The G9 gate settled both the same day, 16:38 to
16:52; the rows and numbers below that changed with it are from after the fix.

| Step of T083 | Result |
|---|---|
| 1 placeholders | green |
| 2 scope fence | green |
| 3 retired rule, `vstId` | green |
| 4 ORCH, evidence scripts, host source rules, fixture isolation | green |
| 5 four lints | green |
| 6 compile database | green for every file of the phase; one unchanged probe file is skipped (point 2 below) |
| 6 clang-tidy | green: 30 files, 0 errors, 0 warnings (point 1 below) |

## Settled in the G9 gate

### 1. Eight clang-tidy warnings, fixed

No suppression was added and no message, value or assertion changed its meaning. Places are those of the first run.

| Place below `apps/krate-demo/host/` | Check | Fix |
|---|---|---|
| `src/midi_mapping.cpp:100` | `cppcoreguidelines-pro-type-member-init` | both arrays in the constructor's initializer list; the body still fills them with -1 |
| `src/schedule.cpp:120`, `:175` | `performance-inefficient-string-concatenation` | `std::string::append`; the same texts |
| `tests/profundum_test.cpp:476` | `modernize-return-braced-init-list` | a named `json` built with parentheses; braces could wrap the array in another array |
| `tests/run_table_test.cpp:355`, `:364` | `modernize-use-integer-sign-comparison` | `std::cmp_greater`; a signed local for the `CHECK`, so a failure still prints both numbers |
| `tests/run_table_test.cpp:381`, `:382` | `readability-simplify-boolean-expr` | the same condition by DeMorgan |

Run again after it: the build (no warning), the NATIVE gate, `host-real.log`, clang-tidy, the host source rules, `lint-odr`.
`KrateDemoHostProfundum_Controllers`, the user of the changed helper in `profundum_test.cpp`, is hidden: it compiles, and lane B25 runs it.

### 2. One "Skipping" line, allowed

The log has `Skipping (not in compile_commands.json on this platform): apps\krate-demo\fixture-plugin\src\fixture_probe_popups.cpp`.
The wording of T083 step 6 and plan §8.2 allows no such line. It overlooks a decision that stands since Phase 3:

- `specs/krate-demo-phase3/plan.md`, PD15: `VSTWORK_BUILD_KRATE_DEMO_PROBES` stays OFF in `build/windows-ninja`, and this file is the one
  allowed skip, because it is probe code. `tidy-vacuity-check.mjs:19`, which this phase runs, has it as `ALLOWED_SKIP`. The root
  `CMakeLists.txt` says at the option that it is configured only in `build/krate-demo-probes`.
- The spec (FR-054, SC-019) asks for clang-tidy on the changed files. This file has no diff against the phase base, and neither it nor its
  header includes a changed header, so nothing of this phase is left unread.
- Phase 9 has the same line (`specs/krate-demo-phase9/evidence/records/closing.md:152-154`).

So the tree was not configured with the option ON. The exception is written down in `tasks.md`, "Defects found".

## 1. Placeholders

- `grep -rn "PLACEHOLDER(T0"` over `host/` and `fixture-plugin/`: no hit.
- `notImplemented` over `src/`, `tests/` and `contracts/`: one hit, its own definition in `src/placeholder.ts`. No file imported it, so
  `src/placeholder.ts` is removed. All ORCH results below are from after the removal.

## 2. Scope fence

- `git status --short -uall`: 499 paths, compared one by one with the list of rule 1. None is outside it.
- `git diff --stat <phase base> -- plugins dsp cmake extern tools .claude CMakeLists.txt tests`: empty.
- The same for `package.json`, the lockfiles, the tsconfigs, `eslint.config.mjs`, the vitest configurations and `host-protocol.lock.json`: empty.
- No commit since the phase base.

## 3. The retired rule and `vstId`

- `midi_type_not_supported` under `apps/krate-demo`: four lines in two tests, `authoring-doc.test.ts:1124-1125` and
  `format-doc.test.ts:593-594`. Both plant the name to prove that the check finds it.
- `vstId`: 1342 JSON files read. None of the 5 `midi` members has a `vstId` or `paramId`. No catalog has a `vstId` except the four
  `contracts/catalog/fixtures/invalid/planted-vstId-*.json`, which the schema must refuse. The catalog schema and the `midi`
  member of the snapshot schema do not name it.

## 4. Test runs

| Check | Last lines |
|---|---|
| `npm run typecheck`, `lint`, `check:no-ai`, `check:plugin-names` | exit 0 each; `static-checks.log` |
| `npx vitest run` | `Test Files  253 passed (253)`, `Tests  5532 passed (5532)`, 161.08 s |
| `npm run test:contracts` | `tests 820`, `pass 820`, `fail 0`, `skipped 0` |
| `node --test` on the four `.test.mjs` below `evidence/` | `tests 57`, `pass 57`, `fail 0`, `skipped 0` |
| host source rules | `tests 9`, `pass 9`, `fail 0`, `skipped 0` |
| fixture isolation | `tests 17`, `pass 17`, `fail 0`, `skipped 0` |

T083 did not run the NATIVE gate. The run after the fix, 16:51 (`F:/tmp/gate/p25g9-fix/gate.log`):

```
GATE GREEN krate_demo_host_tests cases=110 assertions=30993 | krate_demo_fixture_tests cases=57 assertions=74971 wall=19.0s workers=7 logs=F:\tmp\gate\krate-demo-phase25-G9_Integration-a1-fix
```

## 5. Lints

```
lint-odr: OK — 1212 definitions scanned, no cross-file name collisions.
lint-serial-test-runs: clean (76 files)
lint-test-scope: OK
lint-tidy-scope: OK
```

The three plugin lints were not run: no plugin changed.

## 6. The compile database

`build/windows-ninja/compile_commands.json`, written 13:59:58, is newer than every `CMakeLists.txt` it depends on in this phase (the last at 13:02:34).

- `tidy-vacuity-check.mjs --db build/windows-ninja/compile_commands.json`: `PASS`, 2402 entries, 347 with `KRATE_PRESENTATION_API=1`.
- All seven new `.cpp` files of correction 2 are in it, and so are the other 22 changed or new `.cpp` files of the phase.
- `KRATE_PRESENTATION_API` is ON; `VSTWORK_COPY_TO_VST3_FOLDER` and `VSTWORK_INSTALL_PRESETS` are OFF.
- clang-tidy analysed 30 files: those 29, and `host_test_support.cpp` for its changed header.

## What proves each SC

Input for the comply step. "Native gate" is the run in section 4. "Vitest" and "contracts" are the runs in section 4, in
`tests/unit/` and `contracts/`. The table names where the proof is; it does not judge each bullet of the spec.

| SC | Proof | State |
|---|---|---|
| 001 | `KrateDemoHost_DeliversControllers` (`midi_delivery_test.cpp`) | native gate green |
| 002 | `KrateDemoHost_ReadsMidiMapping` (`midi_mapping_test.cpp`), `KrateDemoFixture_MapsControllersAndPrograms` (`fixture_midi_test.cpp`) | native gate green |
| 003 | `KrateDemoHost_MappingChangeRepublished` (`midi_mapping_test.cpp`) | native gate green |
| 004 | `KrateDemoHost_RefusesUnmappedControllers` (`midi_upload_test.cpp`) | native gate green |
| 005 | `KrateDemoHost_ReturnsControllersOnEveryEnd` (`midi_return_test.cpp`) | native gate green |
| 006 | `KrateDemoHost_AudioThreadAllocatesNothing` (`alloc_test.cpp`) | native gate green |
| 007 | `host-midi.test.ts` "SC-007 controller ramps"; `host-adapter.test.ts` "an older host (phase 25 FR-013, SC-007)" | vitest green |
| 008 | `reports-before.test.ts`, three cases "SC-008"; `records/reports-before/` | vitest green |
| 009 | `validator-rules.test.ts`, `validator-midi.test.ts`, `validator-quality-rules.test.ts`; also `validator-timeline-rules.test.ts` "SC-009 controllers and programs" | vitest green |
| 010 | `timeline.test.ts`, eight cases "SC-010"; `controllers.test.ts` | vitest green |
| 011 | real part: `metadata-fixture.test.ts` "(Phase 25 SC-011)" in `host-real.log`. Rest: `metadata-generate.test.ts` "what the plugin listens to (Phase 25)", `metadata-midi.test.ts`, `authoring-catalog.test.ts` "krate-demo-phase25 FR-044", `catalog-complete.test.ts` "SC-011", `validator-tables.test.ts`; `snapshots.md` | real host and vitest green |
| 012 | `format-doc.test.ts` "SC-012 the six MIDI actions each have a worked example with 0 findings"; `authoring-doc.test.ts` | vitest green |
| 013 | `authoring-examples-profundum.test.ts` "SC-013"; `authoring-pack-profundum.test.ts` "SC-013" | vitest green |
| 014 | `compile.test.ts`, `engine-pieces.test.ts`, `engine-segment-holds.test.ts` (each "krate-demo-phase25 SC-014"), `engine-log-view.test.ts` "(FR-048, SC-014)", `engine-start-values.test.ts` "(phase 25 FR-047, SC-014)", `engine-cleanup.test.ts` "notesReleased with a note held and the bend and the pedal away from their defaults" | vitest green |
| 015 | `tests/host-real/host-midi.test.ts`, three cases "SC-015"; `host-real.log`: 23 passed, 1 skipped (spec B-13, lane W25) | real host green, run again after the fix |
| 016 | `npm run test:contracts`; `host-protocol-contract.test.mjs:248` "Phase 25 leaves the lock file as it was" | contracts green |
| 017 | lane B25, `KrateDemoHostProfundum_Controllers` | pending-lane |
| 018 | lane W25; its files: `lane-projects-phase25.test.ts` | pending-lane; the file check is green |
| 019 | static part: `static-checks.log`. Build part: lane B25 | static part green; build part pending-lane |
| 020 | lane B25, `KrateDemoHost_RealtimePacingBound`, `KrateDemoHost_RealtimePacingWithControllers` | pending-lane |
| 021 | the user's roadmap pull request; `lanes.md`, "PENDING-CI" | pending-ci |
| 022 | `specs/Krate-demo-roadmap.md:99-101`, "Q15, addition (Phase 25, FR-057)" | present, with all four parts |
| 023 | `format-doc.test.ts`, the cases "SC-023" | vitest green |
| 024 | `KrateDemoHost_RunKeepsItsParameterIndices`, `KrateDemoHost_StoppedProgramKeepsOrder` (`run_table_test.cpp`) | native gate green |
