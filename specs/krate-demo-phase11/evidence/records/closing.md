# Phase 11 closing record (T092)

Task: `specs/krate-demo-phase11/tasks.md` T092. Proves SC-024 and SC-030; prepares SC-025 (`spec.md`, "Success criteria").

- Date: 2026-12-25
- HEAD: `c91dfcbdb168404528c1b2347d46b0f87ce5cbe4`, which is the phase base (`records/start.md:3`). The phase's work is
  uncommitted in the working tree, so every result below is about the working tree.
- Every command ran from the repository root. Each row quotes the last line of the output and the exit code.
- This task built no C++ and ran no Catch2 case. Those verdicts belong to the closing gate and the lanes.

## 1. Placeholders

| Command | Last line | Exit |
|---|---|---|
| `grep -rn "PLACEHOLDER(" plugins/profundum apps/krate-demo/fixture-plugin` | (no output) | 1, no match |

## 2. Lints

SC-024's seven:

| Command | Last line | Exit |
|---|---|---|
| `node tools/lint-presentation-api-guard.js` | `lint-presentation-api-guard: OK - 909 files, no KRATE_PRESENTATION_API outside controller or editor code` | 0 |
| `node tools/lint-plugin-editor-baseline.js` | `lint-plugin-editor-baseline: OK - 9 plugins carry the update check, the version label and the editor zoom` | 0 |
| `node tools/lint-plugin-state-paths.js` | `lint-plugin-state-paths: OK - 9 plugins, 0 baseline entries left` | 0 |
| `node tools/lint-audio-thread-allocations.js` | `lint-audio-thread-allocations: OK - 0 hit(s), all in the baseline` | 0 |
| `node tools/lint-option-menu-popup.js` | `lint-option-menu-popup: OK - 622 files, every option menu popup takes a callback` | 0 |
| `node tools/lint-process-allocation-probe.js` | `lint-process-allocation-probe: OK - 9 plugins` | 0 |
| `node tools/lint-block-rate-probe.js` | `lint-block-rate-probe: OK - 9 plugins` | 0 |

The other six:

| Command | Last line | Exit |
|---|---|---|
| `node tools/lint-odr.js` | `lint-odr: OK — 1192 definitions scanned, no cross-file name collisions.` | 0 |
| `node tools/lint-serial-test-runs.js` | `lint-serial-test-runs: clean (76 files)` | 0 |
| `node tools/lint-test-scope.js` | `lint-test-scope: OK` | 0 |
| `node tools/lint-tidy-scope.js` | `lint-tidy-scope: OK` | 0 |
| `node tools/lint-gate-mirrors-ci.js` | `lint-gate-mirrors-ci: OK (72 workflow checks, all mirrored)` | 0 |
| `node tools/wrap-test-unity.js --check dsp/tests plugins` | `unwrapped but wrappable 0, already wrapped 1200, left alone 76, wrongly wrapped 0` | 0 |

Baselines: `git diff --name-only <phase base>` and `git status --porcelain=v1 --untracked-files=all`, over the 18 tracked files
that match `tools/*baseline*` and `plugins/*baseline*`, print nothing. No baseline changed.

## 3. Scope fence (rule 1)

The paths are `git diff --name-only <phase base>` plus `git ls-files --others --exclude-standard`. A one-off Node script (agent
scratch, not committed) matched each against rule 1's list.

| Command | Last line | Exit |
|---|---|---|
| `node <scratch>/fence.mjs c91dfcbdb168404528c1b2347d46b0f87ce5cbe4` (before this file was written) | `scope fence: 79 path(s) (14 tracked, 65 untracked), 0 new outside rule 1` | 0 |

Three of the 79 paths are outside rule 1. They are not this phase's: `records/start.md` lists all three as present before the
first task. They are `macos.txt` and `specs/krate-demo-phase14/evidence/records/lane-b14/{build.log,result.json}`. The phase
commit must leave them out.

The 14 tracked changes: `.github/workflows/demo-ci.yml`; `apps/krate-demo/fixture-plugin/tests/fixture_bundle_test.cpp`;
`apps/krate-demo/probes/driver/{launch-env,launch-env.test,probe-driver}.mjs`; `plugins/profundum/{CLAUDE.md,CMakeLists.txt}`;
`plugins/profundum/src/controller/controller.{cpp,h}`; `plugins/profundum/tests/CMakeLists.txt`;
`plugins/profundum/tests/unit/controller/editor_layout_test.cpp`; `specs/krate-demo-phase11/{spec,tasks}.md`;
`specs/krate-demo/contracts/presentation-api.md`.

Must be empty, and is, in both the diff and the untracked list: `plugins/profundum/resources/`, `src/processor/`,
`src/parameters/`, `src/preset/`, `src/engine/`, `src/plugin_ids.h`, `tests/block_rate_baseline.txt`, `MANUAL.md`, `CHANGELOG.md`
(all under `plugins/profundum/`), `plugins/shared/`, `tests/test_helpers/`. All eleven paths exist, so the check is not vacuous.

**For the comply step: `spec.md` holds one edit more than T001's record names.** `records/start.md` lists three refinements.
The fourth is Q9 with the matching text of FR-014: `header.page_strip` and `advanced.tab_strip` became `header.page_switch` and
`advanced.tab_switch`, and `tasks.md` follows in one line. It comes from T070's finding (`identifier-review.md`, "Finding,
resolved"). The spec records the answer as a recommended one, applied under the blanket approval of 2026-12-25, not answered by
the user one by one.

## 4. Source checks and script tests

| Command | Result | Exit |
|---|---|---|
| `node --test specs/krate-demo-phase11/evidence/phase11-sources.test.mjs` | tests 14, pass 14, fail 0, skipped 0 | 0 |
| `node --test specs/krate-demo-phase11/evidence/test-profile.test.mjs` | tests 13, pass 13, fail 0, skipped 0 | 0 |
| `node --test specs/krate-demo-phase11/evidence/lane-s11.test.mjs` | tests 10, pass 10, fail 0, skipped 0 | 0 |
| `node --test specs/krate-demo-phase11/evidence/lane-o11-off-tree.test.mjs` | tests 11, pass 11, fail 0, skipped 0 | 0 |
| `node --test specs/krate-demo-phase11/evidence/asan-lifecycle.test.mjs` | tests 10, pass 10, fail 0, skipped 0 | 0 |
| `node --test specs/krate-demo-phase11/evidence/lane-b11-u11.test.mjs` | tests 24, pass 24, fail 0, skipped 0 | 0 |
| `node --test specs/krate-demo-phase11/evidence/lane-w11-window.test.mjs` | tests 13, pass 13, fail 0, skipped 0 | 0 |

`node --check` passes on every `.mjs` file of `specs/krate-demo-phase11/evidence/`.

SC-030's history rule has only its first half so far: until `compliance.md` holds the closing verdict, it checks the seeded
negative and the file set (`tasks.md` T080). The tests of the lane scripts prove the scripts' logic, not the lanes.

## 5. The clang-tidy tree sees the new files

| Command | Last line | Exit |
|---|---|---|
| `"C:/Program Files/CMake/bin/cmake.exe" --preset windows-ninja -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF` | `-- Build files have been written to: F:/projects/iterum/build/windows-ninja` | 0 |
| `node specs/krate-demo-phase3/evidence/tidy-vacuity-check.mjs --db build/windows-ninja/compile_commands.json` | `plugins/shared/src/presentation/vst3/presentation_transport.cpp: present`, after `PASS` and `2351 entries; 215 with KRATE_PRESENTATION_API=1` | 0 |

- The database has an entry for `presentation_provider.cpp`, `presentation_menus_test.cpp` and `fixture_bundle_test.cpp`. The
  fence script checked the rest: `changed .cpp in the database: 27 of 27; missing: none`.
- `build/windows-ninja/CMakeCache.txt` afterwards: `KRATE_PRESENTATION_API` ON, both install switches OFF.
- The configure log has one CMake warning, from third-party code: `build/windows-ninja/_deps/pffft-src/cmake/FindMIPP.cmake:23`.
- clang-tidy itself did not run in T092. Its results, and the ON build log, are in section 6. SC-025 stays open only for
  lane O11's OFF build log.

## 6. After T092: clang-tidy, and the fixes of the compliance review

All on 2026-12-25, HEAD `c91dfcbdb168404528c1b2347d46b0f87ce5cbe4`, on the uncommitted working tree.

**clang-tidy (SC-025).** Tree `build/windows-ninja`: `KRATE_PRESENTATION_API` ON, both install switches OFF. Scope: the files
changed since HEAD. The two runs cover all 27 changed `.cpp` files.

| Command | Files analyzed | Errors | Warnings | Finished |
|---|---|---|---|---|
| `pwsh -NoProfile -File tools/run-clang-tidy.ps1 -Target profundum -BuildDir build/windows-ninja -Jobs 4` | 26 | 0 | 0 | 07:01, after the last C++ edit before the phase commit |
| `pwsh -NoProfile -File tools/run-clang-tidy.ps1 -Target krate-demo -BuildDir build/windows-ninja -Jobs 4` | 1 (`fixture_bundle_test.cpp`) | 0 | 0 | 06:40; neither that file nor a header it includes changed since |

**clang-tidy again, after the W11 fix.** Commit `4c29cc47f` (12:56) changed four Profundum `.cpp` files after the runs above:
`src/ui/presentation_{editor,menus}.cpp` and `tests/unit/presentation/presentation_{tabs,tooltip}_test.cpp`. This run covers
exactly those four, at HEAD `4534b63e902fa8287b9262233bc25c3af667019a`, same tree and switches; all four entries in the compile
database carry `KRATE_PRESENTATION_API=1`. No later commit changes a file under `plugins/`.

| Command | Files analyzed | Errors | Warnings | Finished |
|---|---|---|---|---|
| `pwsh -NoProfile -File tools/run-clang-tidy.ps1 -Target profundum -BuildDir build/windows-ninja -Jobs 4 -Base b010e829d` | 4 | 0 | 0 | 15:53, exit 0 |

**Terminal events (FR-037, SC-014).** The first version kept at most 256 waiting terminal events and dropped the older ones
with their records. Rule 5 of the contract allows no such loss, so the waiting events are now a list of their own
(`presentation_operations.{h,cpp}`, plan PD17). `Profundum_PresentationOperations` expects all 300 events of 300 requests
refused without an editor.
- Before the fix: exit 42, `258 (0x102) == 302 (0x12e)`; the first event was operation 45's instead of operation 1's.
- After it: exit 0, `All tests passed (10414 assertions in 1 test case)`.

**Control-tag names (SC-032, SC-036).** Both rows of `spec.md` now name the exemption that FR-016 (Q2) forces: `Character`,
`Mass` and `Polyphony`, in the schema document only. `Profundum_PresentationBounds` now searches every other document of the
case for the three as well: exit 0, 2463 assertions. `Profundum_PresentationElementText`: exit 0, 115 assertions.

**Closing gate, again.**

| Check | Result |
|---|---|
| `node tools/check-build-warnings.js` on the ON build log | `check-build-warnings: OK`, exit 0 |
| `run-gate.js` through `test-profile.mjs` | `GATE GREEN profundum_tests cases=296 assertions=10471357 \| krate_demo_fixture_tests cases=2 assertions=45` |
| The seven lints of SC-024, `lint-odr.js` and the unity check of section 2 | exit 0 each, last lines as in section 2 |
| `phase11-sources.test.mjs` | tests 14, pass 14, fail 0 |

## Deferred to the main loop at close

After the closing gate and the phase commit, one at a time, in the order of `evidence/lanes.md`. None has run yet.

1. **O11** (SC-022 OFF half, SC-023, SC-025 OFF log): `node specs/krate-demo-phase11/evidence/lane-o11-off-tree.mjs`
2. **A11** (SC-018), after O11: `node specs/krate-demo-phase11/evidence/asan-lifecycle.mjs`
3. **B11** (SC-026): `node specs/krate-demo-phase11/evidence/lane-b11-build.mjs`
4. **W11** (SC-028), after B11 passed for HEAD, on the user's prepared desktop:
   `node specs/krate-demo-phase11/evidence/lane-w11-window.mjs`, then fill in `records/lane-w11/judgement.md`
5. **U11** (SC-027), only after the user has said that Profundum is unloaded from every host, because this build installs it:
   `node specs/krate-demo-phase11/evidence/lane-u11-off.mjs --plugin-unloaded`

Then the user's CI (SC-029): the one roadmap pull request into `main`, which the user opens (`lanes.md`, "PENDING-CI").

**The ON gate again, after the W11 fix.** At `4534b63e9`, 2026-12-25, tree `build/krate-demo-probes` (option ON), through
`test-profile.mjs`: `node tools/run-gate.js --share 4 --base c91dfcbdb168404528c1b2347d46b0f87ce5cbe4 --bin
build/krate-demo-probes/bin/Release --filter '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' profundum_tests
krate_demo_fixture_tests`. Exit 0, `GATE GREEN profundum_tests cases=296 assertions=10489641 | krate_demo_fixture_tests cases=46 assertions=35943 wall=457.4s workers=7`.
