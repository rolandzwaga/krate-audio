# Krate Demo Phase 3: integration close (T161)

- **Task:** T161 (`specs/krate-demo-phase3/tasks.md`, "T161"). **Date:** 2026-12-16.
- **Tree:** `feat/krate-demo` at `45f567b0` plus the phase's uncommitted work (G1 to G15 and T160). Nothing was built
  by this task; the binaries in `build/krate-demo-probes` are current (`krate_demo_fixture_tests.exe` 14:00:00,
  `shared_tests.exe` 13:46:38, `krate_demo_host_spike.exe` 13:55:44, all +0100; `find -newer` over
  `apps/krate-demo/fixture-plugin`, `plugins/shared/src`, `plugins/shared/tests` and the spike finds no newer source).
- Each step below gives its command, its last line and its exit code. Logs are under `F:/tmp/gate/`.
- **Verdict: RED on step 1 only (SC-010).** Every other step is green.

| Step | Result |
|---|---|
| 1. Tidy database and clang-tidy (SC-010) | **RED**: database ON, vacuity guard PASS ×3, but `Warnings: 1839` (krate-demo) and `Warnings: 309` (shared); `records/tidy.md` |
| 2. Lints | green, 15 of 15 exit 0 |
| 3. Node checks | green, 10 of 10 exit 0 |
| 4. Gates of record (SC-002, SC-003) and the ON listing (SC-026) | `GATE GREEN` ×2; 26 `[presentation]` cases listed |
| 5. SC-028 positive control | exit 1 as required |
| 6. Greps (SC-011, SC-020, SC-023, SC-025, SC-029) | all as required |
| 7. SC-001 listing 3 | `identical` to listing 1 and to listing 2 |

## 1. Tidy database and clang-tidy (PD15, R-1; SC-010)

Full record: `specs/krate-demo-phase3/evidence/records/tidy.md`.

```
$ "C:/Program Files/CMake/bin/cmake.exe" --preset windows-ninja -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF
-- Build files have been written to: F:/projects/iterum/build/windows-ninja
[exit 0]   (MSVC environment from Launch-VsDevShell.ps1; CMAKE_CXX_COMPILER_ID = MSVC 19.44.35230.0)
$ node specs/krate-demo-phase3/evidence/tidy-vacuity-check.mjs --db build/windows-ninja/compile_commands.json
  plugins/shared/src/presentation/vst3/presentation_transport.cpp: present      (2336 entries; 82 with KRATE_PRESENTATION_API=1)
[exit 0]
$ pwsh -NoProfile -File tools/run-clang-tidy.ps1 -Target krate-demo -BuildDir build/windows-ninja -Jobs 4
============================================================     (summary: Files analyzed: 28, Errors: 0, Warnings: 1839)
[exit 0]   RED: Warnings is not 0
$ node specs/krate-demo-phase3/evidence/tidy-vacuity-check.mjs --log F:/tmp/gate/krate-demo-phase3-T161-tidy-krate-demo.log
  allowed skip apps/krate-demo/fixture-plugin/src/fixture_probe_popups.cpp (probe code, not tidied)
[exit 0]
$ pwsh -NoProfile -File tools/run-clang-tidy.ps1 -Target shared -BuildDir build/windows-ninja -Jobs 4
============================================================     (summary: Files analyzed: 8, Errors: 0, Warnings: 309)
[exit 0]   RED: Warnings is not 0
$ node specs/krate-demo-phase3/evidence/tidy-vacuity-check.mjs --log F:/tmp/gate/krate-demo-phase3-T161-tidy-shared.log
  6 skipped TU line(s)      (Linux-only and libcurl files; none presentation or fixture)
[exit 0]
```

419 distinct warnings across 25 files (`tidy.md` §3 lists each file and check). The task's rule "any red line is fixed
in its owning file before this task returns" cannot be met inside T161's file list, which holds evidence files only;
the red is surfaced to the main loop instead.

## 2. Lints (log `F:/tmp/gate/krate-demo-phase3-T161-lints.log`)

```
$ node tools/lint-serial-test-runs.js                     lint-serial-test-runs: clean (76 files)                                     [exit 0]
$ node tools/lint-test-scope.js                           lint-test-scope: OK                                                         [exit 0]
$ node tools/lint-tidy-scope.js                           lint-tidy-scope: OK                                                         [exit 0]
$ node tools/lint-odr.js                                  lint-odr: OK — 1160 definitions scanned, no cross-file name collisions.     [exit 0]
$ node tools/lint-plugin-editor-baseline.js               lint-plugin-editor-baseline: OK - 9 plugins carry the update check, the version label and the editor zoom   [exit 0]
$ node tools/lint-plugin-state-paths.js                   lint-plugin-state-paths: OK - 9 plugins, 0 baseline entries left            [exit 0]
$ node tools/lint-audio-thread-allocations.js             lint-audio-thread-allocations: OK - 0 hit(s), all in the baseline           [exit 0]
$ node tools/lint-audio-thread-allocations.js --self-test lint-audio-thread-allocations --self-test: OK - 24 cases                    [exit 0]
$ node tools/lint-option-menu-popup.js                    lint-option-menu-popup: OK - 601 files, every option menu popup takes a callback   [exit 0]
$ node tools/lint-finite-bitmask.js                       lint-finite-bitmask: clean                                                  [exit 0]
$ node tools/lint-nonfinite-symbols.js                    lint-nonfinite-symbols: all clear (17 guarded files)                        [exit 0]
$ node tools/lint-unordered-serialization.js              lint-unordered-serialization: OK (891 files)                                [exit 0]
$ node tools/lint-presentation-api-guard.js               lint-presentation-api-guard: OK - 889 files, no KRATE_PRESENTATION_API outside controller or editor code   [exit 0]
$ node tools/lint-presentation-api-guard.js --self-test   lint-presentation-api-guard --self-test: OK - 15 cases                      [exit 0]
$ node tools/check-presentation-absent.js --self-test     check-presentation-absent self-test: 8 cases OK                             [exit 0]
```

## 3. Node checks (log `F:/tmp/gate/krate-demo-phase3-T161-node.log`)

```
$ node apps/krate-demo/probes/checks/no-input-injection.mjs               no-input-injection: 0 hit(s)                    [exit 0]
$ node apps/krate-demo/probes/checks/no-input-injection.mjs --self-test   no-input-injection self-test: 34/34 ok          [exit 0]
$ node apps/krate-demo/probes/checks/no-ai-no-network.mjs                 no-ai-no-network: 0 hit(s)                      [exit 0]
$ node apps/krate-demo/probes/checks/no-ai-no-network.mjs --self-test     no-ai-no-network self-test: 32 cases, 0 failed  [exit 0]
$ node --test apps/krate-demo/probes/checks/*.test.mjs                    ℹ tests 348 / ℹ pass 348 / ℹ fail 0            [exit 0]
$ node --test "apps/krate-demo/contracts/presentation/*.test.mjs"         ℹ tests 52 / ℹ pass 52 / ℹ fail 0              [exit 0]
$ node --test apps/krate-demo/fixture-plugin/tests/*.test.mjs (SC-004)    ℹ tests 21 / ℹ pass 21 / ℹ fail 0              [exit 0]
$ node apps/krate-demo/probes/checks/check-records.mjs (SC-012)           check-records: 0 error(s), 23 accepted pending  [exit 0]
$ node specs/krate-demo-phase3/evidence/check-case-list-and-hashes.mjs --cases --hashes (SC-002, SC-022)
  --cases (SC-002): PASS, 41 of 41 FR-053 case names listed; --hashes (SC-022): PASS
  last line: "  EQUAL fixture_candidate_c_test.cpp 00b67a1938f7a99ef2c668d8b621971410a777c76a9be6ff2aca9fb869d1f9e8"   [exit 0]
$ node specs/krate-demo-phase3/evidence/fr117-sentence-check.mjs (SC-029) clean: 4 documents                              [exit 0]
```

`check-records.mjs` was run again after this task's `lanes.md` edit: same last line, exit 0. The 23 accepted pending
values are the `pending: lane W|T|P` fields and `P3-12`'s two `pending: CI` fields.

## 4. Gates of record (SC-002, SC-003) and the final ON listing (SC-026)

**Deviation, recorded.** The spec's two commands, run verbatim, are refused by `tools/run-gate.js` before any case runs:

```
$ node tools/run-gate.js --share 4 --bin build/krate-demo-probes/bin/Release --filter '[krate-demo]~[.]~[performance]~[long]' krate_demo_fixture_tests
GATE RED usage: every comma (OR) term of the filter must exclude timing tests (~[perf] missing); run those with tools/run-cpu-tests.js
[exit 2]   (the SC-003 command gives the same line, exit 2)
```

`run-gate.js:91-92` requires each OR term to carry `~[performance]`, `~[perf]`, `~[benchmark]` and `~[!benchmark]`. The
added three exclusions select nothing in either executable (listings, no case runs:
`krate_demo_fixture_tests.exe --list-tests "[perf]"`, `"[benchmark]"`, `"[!benchmark]"` and `shared_tests.exe --list-tests
"[presentation][perf]"`, `"[presentation][benchmark]"`, `"[presentation][!benchmark]"` each print `0 matching test
cases`), so the case set is the spec's. The spec rows SC-002 and SC-003 should gain the three exclusions so their
commands run as written.

```
$ node tools/run-gate.js --share 4 --bin build/krate-demo-probes/bin/Release --filter '[krate-demo]~[.]~[performance]~[long]~[perf]~[benchmark]~[!benchmark]' krate_demo_fixture_tests
GATE GREEN krate_demo_fixture_tests cases=39 assertions=26015 wall=1.5s workers=7 logs=f:\tmp\gate\20261216-131435
[exit 0]   (scope line: "build-wide change (CMakeLists.txt) since HEAD: every case of the filter runs")
$ node tools/run-gate.js --share 4 --bin build/krate-demo-probes/bin/Release --filter '[presentation]~[.]~[long]~[performance]~[perf]~[benchmark]~[!benchmark]' shared_tests
GATE GREEN shared_tests cases=26 assertions=10262 wall=0.8s workers=7 logs=f:\tmp\gate\20261216-131437
[exit 0]
```

Logs: `F:/tmp/gate/krate-demo-phase3-T161-gate-sc002.log`, `F:/tmp/gate/krate-demo-phase3-T161-gate-sc003.log`.
Wall clocks 1.5 s and 0.8 s at `--share 4` (7 workers): no further sharding needed.

```
$ build/krate-demo-probes/bin/Release/shared_tests.exe --list-tests "[presentation]"
26 matching test cases
[exit 0]   appended to sc-026-off-tree.txt, step 7: 13 Phase 2 cases + 13 Phase 3 [presentation][vst3] cases
```

## 5. SC-028 positive control (appended to `sc-027-028-guards.txt`)

```
$ node tools/check-presentation-absent.js build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3
build\krate-demo-probes\VST3\Release\KrateDemoFixture.vst3\Contents\x86_64-win\KrateDemoFixture.vst3: presentation interface IID (COM order) at offset 3657160
[exit 1]   as required (bundle built 13:55:38, after the v1 identity: kApiVersion{1, 0}, presentation_contract.h:39)
```

## 6. Greps

- **SC-011** `grep -nE "pluginterfaces/|public.sdk/|vstgui|nlohmann" plugins/shared/src/presentation/presentation_contract.h plugins/shared/src/presentation/presentation_wire_codec.h`
  → 0 lines (grep exit 1).
- **SC-020** `grep -rn KRATE_DEMO_FIXTURE_PROBE_POPUPS apps/krate-demo/fixture-plugin --include=CMakeLists.txt` → one line,
  the probe core only:
  `apps/krate-demo/fixture-plugin/CMakeLists.txt:31:    target_compile_definitions(krate_demo_fixture_probe_core PUBLIC KRATE_DEMO_FIXTURE_PROBE_POPUPS)`.
- **SC-023** `git diff a7bcea25 --stat` (last line ` 88 files changed, 7845 insertions(+), 963 deletions(-)`) piped to
  `grep -cE "run-clang-tidy.sh|tests/test_helpers/"` → 0; and `git status --porcelain --untracked-files=all` holds no
  new file under either path (grep exit 1).
- **SC-025** `grep -rn "VSTWORK_BUILD_KRATE_DEMO\b" --include=CMakeLists.txt --include=*.cmake . --exclude-dir='build*' --exclude-dir=extern --exclude-dir=node_modules`
  → 0 lines: no bare option exists. The same search without `\b` finds only `_PROBES`:
  `./apps/krate-demo/fixture-plugin/CMakeLists.txt:28:if(VSTWORK_BUILD_KRATE_DEMO_PROBES)`,
  `./CMakeLists.txt:1266:option(VSTWORK_BUILD_KRATE_DEMO_PROBES "Build the Krate Demo Phase 1 host spike (Windows only)" OFF)`,
  `./CMakeLists.txt:1268:if(VSTWORK_BUILD_KRATE_DEMO_PROBES AND WIN32)`.
- **SC-029** (explicit build-tree path and the real UID):
  - spike: `specs/krate-demo-phase3/evidence/spike-headless.mjs:39`
    `const BUNDLE = 'build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3'; // explicit build-tree path, never a system folder`;
    the spike itself refuses a module under a system VST3 folder (`apps/krate-demo/probes/host-spike/src/module_path_guard.h:1`).
  - plan `plan.md:983-984`: "the presentation build of a plugin is never installed, the demo host loads it by explicit
    path from its build tree, and it keeps the plugin's real UID (it is the same plugin, not a variant); the fixture
    keeps its own class IDs".
  - plan `plan.md:1346-1348`: "**Presentation builds are loaded, never installed (FR-118).** The spike loads the
    fixture, and from Phase 5 the demo host loads a plugin's presentation build, by explicit path from the build tree,
    behind the same one-root guard (PD7, FR-059). A presentation build keeps the plugin's real UID (it is the same
    plugin)".

## 7. SC-001 listing 3 (every gate has run)

```
$ node specs/krate-demo-phase3/evidence/system-listing.mjs --out specs/krate-demo-phase3/evidence/records/sc001-listing-3.json
C:\Users\scab\Documents\Krate Audio: 13 dirs, 2 files
[exit 0]   (the six roots: user VST3 36 dirs / 45 files, Common Files\VST3 4 / 11, (x86) absent, ProgramData\Krate Audio 90 / 681, Roaming\Krate Audio 9 / 16, Documents\Krate Audio 13 / 2)
$ node specs/krate-demo-phase3/evidence/system-listing.mjs --compare specs/krate-demo-phase3/evidence/records/sc001-listing-1.json specs/krate-demo-phase3/evidence/records/sc001-listing-3.json
identical
[exit 0]
$ node specs/krate-demo-phase3/evidence/system-listing.mjs --compare specs/krate-demo-phase3/evidence/records/sc001-listing-2.json specs/krate-demo-phase3/evidence/records/sc001-listing-3.json
identical
[exit 0]
```

## PENDING-CI

Written into `specs/krate-demo-phase3/evidence/lanes.md`, section "PENDING-CI list": SC-018 (`presentation-windows`),
the CI halves of SC-027 (`build-windows`), SC-028 (`build-windows`, `presentation-windows`) and SC-029 (`build-windows`,
`build-macos`, `build-linux`, `presentation-windows`), and `P3-12`'s two rows (`Records` = `pending: CI
presentation-windows`, `Result` = `pending: CI build-windows`). Lane statuses unchanged.
