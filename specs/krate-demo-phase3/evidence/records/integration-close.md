# Krate Demo Phase 3: integration close (T161)

- **Task:** T161 (`specs/krate-demo-phase3/tasks.md`, "T161", rewritten for retry epoch 1). **Date:** 2026-12-17.
- **Tree:** `feat/krate-demo` at `4fb0814a` (the clang-tidy fixes), clean apart from the untracked `macos.txt`. Nothing
  was built by this task. The binaries in `build/krate-demo-probes` are current: `krate_demo_fixture_tests.exe`
  2026-12-17 01:52:57, `shared_tests.exe` 01:46:26, `KrateDemoFixture.vst3` binary 01:44:44 (all +0100); `find -newer`
  over `apps/krate-demo/fixture-plugin`, `plugins/shared/src` and `plugins/shared/tests` finds no newer source.
  (`krate_demo_host_spike.exe` is from 2026-12-16 13:55:44; T161 does not run it, T170 rebuilds it if the header moves.)
- Each step gives its command, its last line and its exit code. Logs are under `F:/tmp/gate/`, prefix
  `krate-demo-phase3-T161e1-`.
- **Verdict: RED on two steps, neither fixable inside T161's file list.**
  - Step 3, SC-022: `check-case-list-and-hashes.mjs --hashes` FAILs: the six P3-01 candidate files are CRLF on disk.
    Their content is unchanged (with CR stripped, every hash equals its P3-01 listing); a branch checkout under
    `core.autocrlf=true` rewrote their line endings. See step 3.
  - Step 7, SC-001: listing 3 is NOT identical to listings 1 and 2. Every differing file was written while the repo
    was on another branch (`perf/build-speed`), none after the checkout back to `feat/krate-demo`. See step 7.
  - Steps 1, 2, 4, 5, 6 are green; step 1 (SC-010) is green for the first time (epoch 0 read 1839 and 309 warnings).

| Step | Result |
|---|---|
| 1. Tidy database and clang-tidy (SC-010) | green: database ON, vacuity guard PASS x3, `Warnings: 0` (krate-demo, 28 TUs) and `Warnings: 0` (shared, 8 TUs); `records/tidy.md` |
| 2. Lints | green, 15 of 15 exit 0 |
| 3. Node checks | **RED, 9 of 10 exit 0**: `--cases` PASS, `--hashes` (SC-022) FAIL on line endings |
| 4. Gates of record (SC-002, SC-003) and the ON listing (SC-026) | `GATE GREEN` x2; 26 `[presentation]` cases listed |
| 5. SC-028 positive control | exit 1 as required |
| 6. Greps (SC-011, SC-020, SC-023, SC-025, SC-029) | all as required |
| 7. SC-001 listing 3 | **RED**: differs from listing 1 and from listing 2 (exit 1 each), all by writes made on `perf/build-speed` |

## 1. Tidy database and clang-tidy (PD15, R-1; SC-010)

Full record: `specs/krate-demo-phase3/evidence/records/tidy.md`. All from PowerShell with the MSVC environment
(`Launch-VsDevShell.ps1 -Arch amd64 -HostArch amd64`).

```
$ "C:/Program Files/CMake/bin/cmake.exe" --preset windows-ninja -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF
-- Build files have been written to: F:/projects/iterum/build/windows-ninja
[exit 0]   (CMAKE_CXX_COMPILER_ID = MSVC 19.44.35230.0; cache: KRATE_PRESENTATION_API ON, both installs OFF)
$ node specs/krate-demo-phase3/evidence/tidy-vacuity-check.mjs --db build/windows-ninja/compile_commands.json
  plugins/shared/src/presentation/vst3/presentation_transport.cpp: present      (2336 entries; 82 with KRATE_PRESENTATION_API=1)
[exit 0]
$ pwsh -NoProfile -File tools/run-clang-tidy.ps1 -Target krate-demo -BuildDir build/windows-ninja -Jobs 4 -Base 45f567b0
============================================================     (summary: Files analyzed: 28, [OK] Errors: 0, [OK] Warnings: 0)
[exit 0]
$ node specs/krate-demo-phase3/evidence/tidy-vacuity-check.mjs --log F:/tmp/gate/krate-demo-phase3-T161e1-tidy-krate-demo.log
  allowed skip apps/krate-demo/fixture-plugin/src/fixture_probe_popups.cpp (probe code, not tidied)
[exit 0]
$ pwsh -NoProfile -File tools/run-clang-tidy.ps1 -Target shared -BuildDir build/windows-ninja -Jobs 4 -Base 45f567b0
============================================================     (summary: Files analyzed: 8, [OK] Errors: 0, [OK] Warnings: 0)
[exit 0]
$ node specs/krate-demo-phase3/evidence/tidy-vacuity-check.mjs --log F:/tmp/gate/krate-demo-phase3-T161e1-tidy-shared.log
  6 skipped TU line(s)      (Linux-only and libcurl files; none presentation or fixture)
[exit 0]
```

## 2. Lints (log `F:/tmp/gate/krate-demo-phase3-T161e1-lints.log`)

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

## 3. Node checks (log `F:/tmp/gate/krate-demo-phase3-T161e1-node.log`)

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
  --cases (SC-002): PASS, 41 of 41 FR-053 case names listed
  --hashes (SC-022): FAIL
  last line: "  DIFFERS fixture_candidate_c_test.cpp listed 00b67a19...f9e8, on disk 16cb5f0a...675f"   [exit 1]   RED
$ node specs/krate-demo-phase3/evidence/fr117-sentence-check.mjs (SC-029) clean: 4 documents                              [exit 0]
```

The script appended its result lines to `specs/krate-demo-phase3/evidence/sc-002-022-checks.txt`, as it does by design
(it is not in T161's file list; the append is the script's own record).

**SC-022, the red, diagnosed.** All six files under `specs/krate-demo/probes/records/P3-01/candidates/` differ from
their P3-01 hash. Each now holds CRLF line endings (`grep -c $'\r'`: 772, 651, 76, 17, 153, 18 lines) and a
modification time of 2026-12-17 01:25:26 +0100, the instant of `git reflog` entry
`3498ba8d HEAD@{2026-12-17 01:25:26 +0100}: checkout: moving from perf/build-speed to feat/krate-demo`.
`git config core.autocrlf` is `true` and `git check-attr -a` gives these files no attribute, so the checkout wrote them
CRLF. Their content is unchanged: `tr -d '\r' < f | sha256sum` equals the listed hash for all six (`b_test`
`e6a95757...`, `c_test` `00b67a19...`, `message.cpp` `6a2e04a7...`, `message.h` `78bf29bd...`, `view.cpp` `a2295daf...`,
`view.h` `c66b2c30...`), and `git diff` shows nothing. The check hashes bytes as they are, by design (its self-test case
"hashes: line endings changed", `check-case-list-and-hashes.mjs:228-229`). The durable fix is outside T161's files: pin
the directory to LF in `.gitattributes` (as the file already does for the generated architecture artifacts), e.g.
`/specs/krate-demo/probes/records/P3-01/candidates/** -text` or `text eol=lf`, then check the six files out again;
the check then passes without any hash or record changing.

## 4. Gates of record (SC-002, SC-003) and the final ON listing (SC-026)

The commands as the spec now writes them (spec SC-002 and SC-003, with `--base 45f567b0` and the four timing
exclusions), one after the other:

```
$ node tools/run-gate.js --share 4 --bin build/krate-demo-probes/bin/Release --base 45f567b0 --filter '[krate-demo]~[.]~[performance]~[long]~[perf]~[benchmark]~[!benchmark]' krate_demo_fixture_tests
GATE GREEN krate_demo_fixture_tests cases=39 assertions=28599 wall=2.1s workers=7 logs=f:\tmp\gate\20261217-011043
[exit 0]   (scope line: "build-wide change (CMakeLists.txt) since 45f567b0: every case of the filter runs")
$ node tools/run-gate.js --share 4 --bin build/krate-demo-probes/bin/Release --base 45f567b0 --filter '[presentation]~[.]~[long]~[performance]~[perf]~[benchmark]~[!benchmark]' shared_tests
GATE GREEN shared_tests cases=26 assertions=10280 wall=1.1s workers=7 logs=f:\tmp\gate\20261217-011050
[exit 0]
```

Logs: `F:/tmp/gate/krate-demo-phase3-T161e1-gate-sc002.log`, `F:/tmp/gate/krate-demo-phase3-T161e1-gate-sc003.log`.
Wall clocks 2.1 s and 1.1 s at `--share 4` (7 workers): no further sharding needed.

```
$ build/krate-demo-probes/bin/Release/shared_tests.exe --list-tests "[presentation]"
26 matching test cases
[exit 0]   appended to sc-026-off-tree.txt, step 8: the same 26 names as step 7 (13 Phase 2 + 13 [presentation][vst3])
```

## 5. SC-028 positive control (appended to `sc-027-028-guards.txt`)

```
$ node tools/check-presentation-absent.js build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3
build\krate-demo-probes\VST3\Release\KrateDemoFixture.vst3\Contents\x86_64-win\KrateDemoFixture.vst3: presentation interface IID (COM order) at offset 3657688
[exit 1]   as required (bundle built 2026-12-17 01:44:44, v1 identity: kApiVersion{.major = 1, .minor = 0}, presentation_contract.h:39)
```

## 6. Greps

- **SC-011** `grep -nE "pluginterfaces/|public.sdk/|vstgui|nlohmann" plugins/shared/src/presentation/presentation_contract.h plugins/shared/src/presentation/presentation_wire_codec.h`
  → 0 lines (grep exit 1).
- **SC-020** `grep -rn KRATE_DEMO_FIXTURE_PROBE_POPUPS apps/krate-demo/fixture-plugin --include=CMakeLists.txt` → one line,
  the probe core only:
  `apps/krate-demo/fixture-plugin/CMakeLists.txt:31:    target_compile_definitions(krate_demo_fixture_probe_core PUBLIC KRATE_DEMO_FIXTURE_PROBE_POPUPS)`.
- **SC-023** `git diff a7bcea25 --stat` (last line ` 212 files changed, 49189 insertions(+), 1040 deletions(-)`) piped to
  `grep -cE "run-clang-tidy.sh|tests/test_helpers/"` → 0; and `git status --porcelain --untracked-files=all` holds no
  file under either path (grep exit 1).
- **SC-025** `grep -rn "VSTWORK_BUILD_KRATE_DEMO\b" --include=CMakeLists.txt --include=*.cmake . --exclude-dir='build*' --exclude-dir=extern --exclude-dir=node_modules`
  → 0 lines (exit 1): no bare option exists. The same search without `\b` finds only `_PROBES`:
  `./apps/krate-demo/fixture-plugin/CMakeLists.txt:28:if(VSTWORK_BUILD_KRATE_DEMO_PROBES)`,
  `./CMakeLists.txt:1266:option(VSTWORK_BUILD_KRATE_DEMO_PROBES "Build the Krate Demo Phase 1 host spike (Windows only)" OFF)`,
  `./CMakeLists.txt:1268:if(VSTWORK_BUILD_KRATE_DEMO_PROBES AND WIN32)`.
- **SC-029** (explicit build-tree path and the real UID):
  - spike: `specs/krate-demo-phase3/evidence/spike-headless.mjs:39`
    `const BUNDLE = 'build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3'; // explicit build-tree path, never a system folder`;
    the spike refuses a module under a system VST3 folder (`apps/krate-demo/probes/host-spike/src/module_path_guard.h:1`).
  - plan `plan.md:983-984`: "the presentation build of a plugin is never installed, the demo host loads it by explicit
    path from its build tree, and it keeps the plugin's real UID (it is the same plugin, not a variant); the fixture
    keeps its own class IDs".
  - plan `plan.md:1347-1348`: "host loads a plugin's presentation build, by explicit path from the build tree, behind
    the same one-root guard (PD7, FR-059). A presentation build keeps the plugin's real UID (it is the same plugin)".

## 7. SC-001 listing 3 (every gate has run)

```
$ node specs/krate-demo-phase3/evidence/system-listing.mjs --out specs/krate-demo-phase3/evidence/records/sc001-listing-3.json
C:\Users\scab\Documents\Krate Audio: 13 dirs, 2 files
[exit 0]   (takenAt 2026-12-17T01:11:23Z; user VST3 36 dirs / 45 files, Common Files\VST3 4 / 11, (x86) absent,
           ProgramData\Krate Audio 90 / 681, Roaming\Krate Audio 9 / 16, Documents\Krate Audio 13 / 2)
$ node specs/krate-demo-phase3/evidence/system-listing.mjs --compare specs/krate-demo-phase3/evidence/records/sc001-listing-1.json specs/krate-demo-phase3/evidence/records/sc001-listing-3.json
C:\Users\scab\AppData\Roaming\Krate Audio/Vorago/update_state.json      (735 differing paths printed)
[exit 1]   RED
$ node specs/krate-demo-phase3/evidence/system-listing.mjs --compare specs/krate-demo-phase3/evidence/records/sc001-listing-2.json specs/krate-demo-phase3/evidence/records/sc001-listing-3.json
(the same 735 paths)
[exit 1]   RED
```

This retry overwrote epoch 0's listing 3 (taken 2026-12-16 after that epoch's gates, `identical` to 1 and to 2); the
listings are git-ignored (`.gitignore:108`). Listings 1 and 2 were taken 2026-12-15T23:24Z and 23:41Z.

**What differs, by root** (no file added or removed anywhere; dirs unchanged; same counts against listing 1 and 2):

| Root | Changed files | Of which same bytes, new mtime | mtimes of the changed files (+0100) | Kinds |
|---|---|---|---|---|
| `%LOCALAPPDATA%\Programs\Common\VST3` | 45 | 36 | 2026-12-17 01:12:50 .. 01:16:12 | the 9 product bundles (Disrumpo, Gradus, Innexus, Iterum, Membrum, Profundum, Ruinae, Seraphis, Vorago): 9 binaries with new bytes, 36 resources re-copied |
| `%ProgramData%\Krate Audio` | 681 | 681 | 2026-12-17 01:12:50 .. 01:16:12 | every factory `.vstpreset`, re-copied with the same bytes |
| `%APPDATA%\Krate Audio` | 9 | 0 | 2026-12-16 15:49:23 .. 16:12:02 | the 9 plugins' `update_state.json` (`plugins/shared/src/update/update_checker.cpp:310`) |
| `%CommonProgramFiles%\VST3`, `(x86)`, `Documents\Krate Audio` | 0 | | | |

**Attribution.** `git reflog`: `feat/krate-demo` was left for `perf/build-speed` at 2026-12-16 14:21:03 (right after the
phase commit `3498ba8d`, 14:20:55) and checked out again at 2026-12-17 01:25:26. Every changed mtime falls inside that
window: the 9 `update_state.json` between 15:49 and 16:12 on 12-16 (the build-speed commits of 15:15 and 16:28), and the
bundle and preset re-install between 01:12:50 and 01:16:12 on 12-17 (a product build with the default
`VSTWORK_COPY_TO_VST3_FOLDER` / `VSTWORK_INSTALL_PRESETS` ON). Nothing in the listing changed after 01:16:12, so
nothing Phase 3 ran since the checkout (the 4fb0814a rebuild of the phase tree, 01:44 to 01:52, and this task's two
gates of record) wrote to any listed location. No Phase 3 target installs (`build/krate-demo-probes` and
`build/windows-ninja` both configure the installs OFF), and no fixture or `[presentation]` source references the update
checker (`grep -rln "update_state\|UpdateChecker" apps/krate-demo/fixture-plugin plugins/shared/src/presentation plugins/shared/tests/test_presentation_*.cpp` → none).

SC-001's literal assertion ("all three listings are identical") still fails: listings 1 and 2 predate writes made by
other work on this machine. Re-baselining is a ruling for the main loop or the user (for example: take a fresh
before / after-build / after-gates triple around an incremental phase-tree build and the two gates of record, with no
other branch's build in between), not something T161 can decide.

## Main loop after T161 epoch 1 (2026-12-17)

**SC-022 (step 3), fixed.** `.gitattributes` now pins `specs/krate-demo/probes/records/P3-01/candidates/**` to
`text eol=lf`, and the six files were checked out again (`git ls-files --eol`: `i/lf w/lf attr/text eol=lf`).
`node specs/krate-demo-phase3/evidence/check-case-list-and-hashes.mjs --hashes`: all six `EQUAL` (the hashes and the P3-01
listing are unchanged).

**SC-001 (step 7), re-baselined by the main loop.** The ruling the task asked for: a fresh triple, since listings 1 and 2
predate the perf/build-speed installs attributed above. Nothing else ran on the machine in between.
- Before: `records/sc001-listing-4-rebaseline-before.json`; `--compare` with listing 3: `identical`.
- Build: `cmake --build build/krate-demo-probes --config Release --target KrateDemoFixture krate_demo_fixture_tests
  krate_presentation_vst3 shared_tests -- -m:2 /nr:false` → EXIT 0, 0 warning lines (`F:/tmp/gate/kd3-sc001-rebaseline-build.log`).
- After the build: `records/sc001-listing-5-rebaseline-after-build.json`; `--compare` with listing 4: `identical`.
- SC-002 gate: `GATE GREEN krate_demo_fixture_tests cases=39 assertions=28524 wall=2.7s workers=7`; SC-003 gate:
  `GATE GREEN shared_tests cases=26 assertions=10280 wall=1.2s workers=7` (commands of step 4, verbatim).
- After the gates: `records/sc001-listing-6-rebaseline-after-gates.json`; `--compare` with listing 4: `identical`.

SC-001 holds on the re-baseline triple (listings 4, 5, 6). Listings 1 to 3 stay as recorded above.

## PENDING-CI

Already in `specs/krate-demo-phase3/evidence/lanes.md`, section "PENDING-CI list" (written by epoch 0 and unchanged by
this retry; verified against the task's table): SC-018 (`presentation-windows`), the CI halves of SC-027
(`build-windows`), SC-028 (`build-windows`, `presentation-windows`) and SC-029 (`build-windows`, `build-macos`,
`build-linux`, `presentation-windows`), and `P3-12`'s two rows (`Records` = `pending: CI presentation-windows`,
`Result` = `pending: CI build-windows`). Lane statuses unchanged.
