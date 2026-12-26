# Krate Demo Phase 12: the lane register

- **Task:** T090 (`specs/krate-demo-phase12/tasks.md`, G10). **Date:** 2026-12-25.
- Platform: Windows only (user ruling 2026-12-15). Nothing here runs on macOS, Linux or WSL.
- **Sources:** spec "Lanes that need the user or the main loop" (`spec.md:931-969`) and the SC rows (cited per lane); plan
  §7.5 (`plan.md:1051`), §8.3 (:1090), §8.4 (:1106), §10 (:1168); the scripts of T025 and T066 and the demo files of T080.
  Form: `specs/krate-demo-phase11/evidence/lanes.md`.
- **Phase base:** `0573715300ca3a8a58e2acccf11f3d4ab594c1d4` (`records/start.md:3`), read by `phaseBase()`
  (`lane-common.mjs`). The phase is committed; each lane's Status names the HEAD it ran at.
- **Order:** commit; Phase 11's B11 (again), W11 and U11; then B12, C12, CI.
- **Open now:** CI only. B12 and C12 passed at `7db47080d`, and so have Phase 11's three lanes.

## Rules shared by the lanes

- **Who:** the main loop runs B12 and C12, one at a time, with nothing else running. No agent of the workflow runs one and
  none is in a gate. The user prepares the desktop for W11 and C12, unloads Profundum for U11 and opens the pull request
  for CI.
- **Exit codes, both scripts:** 0 passed; 1 a check failed, and the last line (`lane-<id>: FAIL ...`) names which; 2 usage or
  a failed precondition (`lane-<id>: refused: ...`), nothing launched and nothing written. C12 also exits 1 while its
  frames wait for an answer; its last line then says `pending-judgement`.
- **Exit 2 is not a red SC.** Put the precondition right and start the lane again.
- **Busy machine.** Both scripts refuse while a build, clang-tidy, a test executable or `run-gate.js` runs
  (`busyMachine()`).
- **Records.** `records/lane-<id>/result.json` holds HEAD, the phase base, `passed` and `lastLine`, with the logs beside it.
  A run that passes its preconditions replaces the whole folder. The `listing-*.json` files hold real paths of this
  machine and stay local (`.gitignore:112`).
- **HEAD.** Two pairs must run without a commit between them, a records-only commit included: B11 and W11 (W11 accepts only
  a B11 record for the current HEAD), and B12 and C12 (`requireLaneB12ForHead`). Commit Phase 11's records before B12 or
  after C12.
- **Nothing is installed.** B12 builds only in `build/krate-demo-probes`, whose two install switches are OFF. C12 builds
  nothing and loads every plugin from a build tree by path.

## Before B12: Phase 11's lanes

Defined in `specs/krate-demo-phase11/evidence/lanes.md`; B12 checks them and refuses without them. **All three have passed and
none has to run again before the next B12:** `git diff --name-only 4c29cc47f 7db47080d -- plugins dsp cmake extern
CMakeLists.txt` is empty, and both Profundum bundles on disk still have the SHA-256 of the B11 and C12 records.

| Lane | Command | State | Why it is needed |
|---|---|---|---|
| B11, again | `node specs/krate-demo-phase11/evidence/lane-b11-build.mjs` | **Passed 2026-12-25** at `4c29cc47f` | B12 reads its record |
| W11 | `node specs/krate-demo-phase11/evidence/lane-w11-window.mjs`, then the 28 answers in its `judgement.md` | **Passed 2026-12-25** at `4c29cc47f`, 28 of 28 answers "yes" | First look at the ON editor in a real window. The user: desktop unlocked, notifications off, hands off |
| U11 | `node specs/krate-demo-phase11/evidence/lane-u11-off.mjs --plugin-unloaded` | **Passed 2026-12-25** at `0de1ce6fa` | Builds the OFF bundle that C12 uses. The user: Profundum unloaded from every host, and said so |

If a later B11 gives the bundle another SHA-256 than `385c35dd68affac6ff7f88bd89ad3abc19674acee85b148a4c9a3306dfdf500d`,
write the snapshot of FR-067 again before B12 (`records/snapshots.md`, step 3).

## Lane B12: clean build, nothing installed, the timed case

| Field | Value |
|---|---|
| SC | SC-029 (`spec.md:878`); SC-006, the timed case (:697) |
| Who | Main loop, alone |
| First | The user does nothing. The phase is committed: the script refuses when a file under `plugins/`, `dsp/`, `cmake/`, `extern/`, `tests/`, `apps/krate-demo/` or `CMakeLists.txt` is changed or untracked |
| Precondition | W11 passed with 28 answers "yes", U11 passed. B11's record: `passed` true, bundle check exit 1, pluginval exit 0, the recorded SHA-256 equal to the bundle on disk, and no change under `plugins dsp cmake extern CMakeLists.txt` since its HEAD. Both install switches of the tree OFF. CMake answers |
| Exact command | `node specs/krate-demo-phase12/evidence/lane-b12-build.mjs` |
| What it does | Lists the system folders; deletes the object folders of `krate_demo_host`, `krate_demo_host_tests`, `KrateDemoFixture` and `krate_demo_fixture_tests`; one capped build of the four; `tools/check-build-warnings.js` on the log, and a compile line for every C++ file the phase changed; lists the folders again and hashes the Profundum bundle again; after 20 s, alone, `KrateDemoHost_PresentationRealtimeBound` by name. It never builds Profundum |
| Pass | Exit 0, last line `lane-b12: PASS <n> changed C++ files compiled, 0 warnings, system folders and Profundum bundle identical, KrateDemoHost_PresentationRealtimeBound passed` |
| Record | `records/lane-b12/`: `result.json` with path and SHA-256 of five binaries, `build.log`, `warnings.log`, `timed-case.log`, the two listings |
| On a red | A warning or a missing compile line: fix the code or the source list. System folders not identical: stop and tell the user which paths changed, before anything else runs. The timed case: make sure that nothing else ran, let the machine idle and run the lane once more; red again is a defect. Never raise a bar or cut the 200 operations |
| Status | **Passed 2026-12-26** (run 5, at `aaf96dbc7`): `lane-b12: PASS 27 changed C++ files compiled, 0 warnings, system folders and Profundum bundle identical, KrateDemoHost_PresentationRealtimeBound passed`. It ran again for Phase 13 (its FR-065), which changed `src/engine/presentation-tracker.ts`. Before: **Passed 2026-12-25** (run 4, at `7db47080d`): `lane-b12: PASS 25 changed C++ files compiled, 0 warnings, system folders and Profundum bundle identical, KrateDemoHost_PresentationRealtimeBound passed`. Why it ran again: C12 accepts only a B12 record for its own HEAD. Before run 4: the record of run 3 is still valid for SC-029 and SC-006: `git diff --name-only 83848c339 7db47080d` is empty for every path that "Order and stop rule" item 3 lists for B12. But C12 has to run on a newer HEAD and accepts only a B12 record for that HEAD. **Passed 2026-12-25** (run 3, at `83848c339`): `lane-b12: PASS 25 changed C++ files compiled, 0 warnings, system folders and Profundum bundle identical, KrateDemoHost_PresentationRealtimeBound passed`. Run 2 (2026-12-25, at `3bf063c49`) passed: 25 changed C++ files compiled, 0 warnings. Run 1 (2026-12-25, at `0de1ce6fa`) failed on its own source list: it asked for compile lines of the four Profundum files of the W11 fixes (`4c29cc47f`), a Phase 11 commit after this phase's base, and this lane never builds Profundum. The list now leaves out `plugins dsp cmake extern CMakeLists.txt`; for a change there the lane still refuses until B11 has run after it. Their warning-free compile is on record in `specs/krate-demo-phase11/evidence/records/w11-fix-builds/` |

## Lane C12: presentation actions in real recordings

| Field | Value |
|---|---|
| SC | SC-003, window part (`spec.md:674`); SC-013 (:749); SC-019, first and third bullet (:792); SC-021, real plugins (:813); SC-025 (:837); SC-026 (:854); SC-027 (:864); SC-028 (:870) |
| Who | Main loop, on the user's desktop, unattended |
| First | **The user** unlocks the desktop, turns Windows notifications off and leaves mouse and keyboard alone until the lane ends. The script refuses a desktop it does not know to be unlocked; it does not check the notification setting |
| Precondition | B12 passed for the current HEAD and its five binaries still have the recorded SHA-256. The OFF bundle `build/windows-x64-release/VST3/Release/Profundum.vst3` exists and `tools/check-presentation-absent.js` exits 0 on it. FFmpeg on `PATH` or in `KRATE_DEMO_FFMPEG`. `apps/krate-demo/node_modules` installed. The seven projects under `evidence/projects/` with their seeds |
| Exact command | `node specs/krate-demo-phase12/evidence/lane-c12.mjs` |
| What it does | The two hidden window cases; `presentation-fixture.test.ts` and the "spec B-13" case; `metadata` and `export-pack` for Profundum; the eight CLI operations on both plugins and one unknown element; four recorded runs and `null.mjs`; the abort run; the OFF bundle's report, catalog, good run and refused file; one frame per marker. Builds nothing, installs nothing, sends no input event |
| Then | The main loop opens all 15 frames (6 of `profundum`, 9 of `fixture`), replaces every `yes / no` in `records/lane-c12/judgement.md` with its answer and runs `node specs/krate-demo-phase12/evidence/lane-c12.mjs --judge` |
| Pass | First run: exit 1 with the last line `lane-c12: pending-judgement: ...`; this is the expected end, not a red. After `--judge`: exit 0, last line `lane-c12: PASS 38/38 checks` |
| Record | `records/lane-c12/`: `result.json` with every named check, `runs/` (run records, events, execution logs), `frames/`, `judgement.md`, `takes.json`, `null.json`, `catalog-sizes.json`. Projects, WAV copies and command logs stay in `F:/tmp/krate-demo-phase12/lane-c12` |
| On a red | The last line names the failed checks and `result.json` holds their problems. A check that could not be made counts as failed. Answer the frames before a new run: it replaces the folder, `judgement.md` included. An answer "no" is a red like any other. A notification or another window over the editor spoils a frame: run again, no code change. `noHostLeft`: end the named process, then find out why it stayed |
| Status | **Passed 2026-12-26** (run 4, at `aaf96dbc7`): `lane-c12: PASS 38/38 checks`, 15 of 15 frames "yes"; the main loop looked at all 15. No frame is byte-equal to run 3. In the one compared enlarged (`fixture-03`) only the smoothing of letter edges differs. It ran again for Phase 13 (its FR-065), which changed `src/engine/presentation-tracker.ts`. Before: **Passed 2026-12-25** (run 3, at `7db47080d`): `lane-c12: PASS 38/38 checks`, 15 of 15 frames "yes": 10 frames are byte-equal to those of run 2, which the main loop had judged; it looked at the other 5 again. Why it ran again: run 2 did not count for that HEAD: `121c2479b` (2026-12-25, after run 2) changed `src/engine/{compile,run,segment,start-values}.ts` and `tests/host-real/presentation-fixture.test.ts` under `apps/krate-demo/`, which this lane runs. In `segment.ts` it replaced the take poll, which starts the live presentation actions. Windows notifications were not off during run 3 (warning `notifications_not_suppressed` in every log); no toast shows in the frames. Run 2 (2026-12-25, at `83848c339`) passed: `lane-c12: PASS 38/38 checks`, 15 of 15 frames "yes". 11 frames are byte-equal to those of run 1, which the main loop had looked at; it looked at the other 4 again. Run 1 (2026-12-25, at `3bf063c49`): 35 of 38 checks passed, the two frame checks were open, `sc003.hostCases` failed: `KrateDemoHostWindow_PresentationEditorClosed` got `internal error in editor.open`. The case draws with the test executable's own VSTGUI and never initialised it (`HeadlessEditor` does); no agent may run a window case, so nobody had run it. One call added, no assertion changed, then 3 of 3 runs passed, 52 assertions each. The main loop looked at all 15 frames of run 1: each shows what its marker names |

`node specs/krate-demo-phase12/evidence/null.mjs` runs inside the lane. Started alone it only reads what the lane left.

## Lane CI: Windows CI on the roadmap pull request

| Field | Value |
|---|---|
| SC | SC-030 (`spec.md:889`); SC-009 on the real Profundum |
| Who | **The user.** Nothing in this phase pushes or triggers a workflow |
| First | B12 and C12 passed. The user opens the one roadmap pull request into `main` |
| Exact command | none |
| What it does | Runs `demo-ci.yml` and `ci.yml`; the steps that count are under PENDING-CI |
| Exit codes | none: the result of the jobs |
| Record | The run URL below, and the job log lines in `specs/krate-demo-phase12/compliance.md` |
| On a red | Read the log of the new run and name the failing step and target; fix it in a new commit, then apply the stop rule |
| Status | PENDING-CI |

## Order and stop rule

1. Order: B11, W11, U11 (Phase 11), then B12, C12, one at a time, then CI. When B11 runs again after B12 for any reason,
   B12 runs again before C12.
2. Exit 1 other than `pending-judgement`, or a "no" in `judgement.md`, stops the row. The cause is fixed in a **new
   commit**; no bar, tolerance, filter or workload is changed to make a lane pass. A finding that only the user can decide
   goes to the user at once.
3. After the fix, only the lanes whose input changed run again, in the same order:

| Lane | Runs again when this changed since its record |
|---|---|
| B11, W11, U11 | by the table in Phase 11's register. A fix under `plugins/` belongs to Phase 11: also write the snapshot of FR-067 again |
| B12 | `apps/krate-demo/host/`, `apps/krate-demo/fixture-plugin/`, `plugins/`, `dsp/`, `cmake/`, `extern/`, `CMakeLists.txt` or the lane's script; B11 ran again; and always when C12 has to run on a newer HEAD |
| C12 | anything under `apps/krate-demo/` that a run uses, `evidence/projects/`, B12's binaries, the OFF bundle, `lane-c12.mjs` or `null.mjs` |

4. A record that stays valid names an older HEAD. The compliance row then cites that HEAD and the empty
   `git diff --name-only <record HEAD> HEAD -- <paths above>`.
5. Until its record exists, a compliance row stays **PENDING-LANE**: SC-006 (timed case) and SC-029 (B12); SC-003 (window
   part), SC-013, SC-019 (first and third bullet), SC-021 (real plugins) and SC-025 to SC-028 (C12). SC-030, and SC-009 on
   the real Profundum, stay **PENDING-CI**.

## PENDING-CI

Only the roadmap pull request proves these. Line numbers are those of the working tree at this file's writing.

| SC | Job | Step (file:line) | What proves it |
|---|---|---|---|
| SC-030 | `demo-ci.yml` `orchestrator-windows` (:49) | "typecheck" (:69), "lint" (:79), "vitest" (:89), "contract tests" (:106), "presentation wire tests" (:123), "host source rules" (:139), "fixture isolation" (:156), the four `no-ai` and `plugin-names` steps (:172-206) | Green, each step with its one notice; the test steps say `none skipped` |
| SC-030 | `demo-ci.yml` `native-windows` (:212) | "Build native targets" (:272), "Compiler warning check" (:283), "Run native tests" (:316), "host gate messages" (:362), "host real" (:375), "metadata fixture" (:389) | Green, each with its notice. "host real" runs the whole file, "spec B-13" included |
| SC-009 on the real Profundum | `demo-ci.yml` `native-windows` | "metadata profundum" (:403) | Notice `the Profundum metadata catalog cases passed on the real demo host`; `metadata-profundum.test.ts` asserts the stored schema with 275 elements |
| SC-030 | `ci.yml` `build-windows` (:480) | "Validate + resource-check built bundles" (:713), absence check (:758) | Green, with `check-presentation-absent: no presentation interface IID in <n> bundle(s)`, and `Profundum.vst3` among the bundles that the same step's `check-bundle.js` (:755) names. Only bundles of changed plugins are passed to it (:747-750), so a green step that does not name Profundum proves nothing |
| SC-030 | `ci.yml` `test-windows` (:1689) | "Run shard" (:1713), 8 shards | All shards green |

Run URL and job results: (filled in by the main loop once the user reports the run).

### `demo-ci.yml` needs no edit

Read in full on 2026-12-25; the file equals HEAD (last changed in `b7d49710e`). Both jobs still name every file and glob of
this phase (plan §8.3). The lines, shortened only where `...` stands:

```
 93: if ! npm test -- --reporter=default --reporter=json --outputFile.json="$RUNNER_TEMP/vitest.json"; then
110: if ! node --test --test-reporter=tap "contracts/project/*.test.mjs" "contracts/host-protocol/*.test.mjs" ... "contracts/plugin-metadata/*.test.mjs" ... "contracts/demo-file/*.test.mjs" "contracts/validation-report/*.test.mjs" "contracts/catalog/*.test.mjs" ... "contracts/execution/*.test.mjs" ...
126: if ! node --test --test-reporter=tap "apps/krate-demo/contracts/presentation/*.test.mjs" | tee ...
142: if ! node --test --test-reporter=tap "apps/krate-demo/host/tests/*.test.mjs" | tee ...
175: if node tools/lint-demo-no-ai.js --self-test; then
184: if node tools/lint-demo-no-ai.js; then
193: if node tools/lint-demo-plugin-names.js --self-test; then
202: if node tools/lint-demo-plugin-names.js; then
276: if cmake --build build ... --target krate_demo_host krate_demo_host_tests KrateDemoFixture krate_demo_fixture_tests krate_presentation_vst3 shared_tests Profundum profundum_tests 2>&1 | tee build-output.log; then
321: printf 'krate_demo_host_tests\nkrate_demo_fixture_tests\nshared_tests\n' > build/test-manifest.txt
368: if npm run test:host -- tests/host-real/host-gate-messages.test.ts; then
382: if npm run test:host -- tests/host-real/host-real.test.ts; then
396: if npm run test:host -- tests/host-real/metadata-fixture.test.ts; then
410: if npm run test:host -- tests/host-real/metadata-profundum.test.ts; then
```

`npm test` is `vitest run` (`apps/krate-demo/package.json`), which collects every new file of `tests/unit/`, the probe
checks (`probe-checks.test.ts`) and the lane's demo files (`lane-projects-phase12.test.ts`) among them. The path filters
(:12-24, :26-38) do not hold `specs/krate-demo-phase12/evidence/projects/`, which that last test reads. The roadmap pull
request changes `apps/krate-demo/**`, so it starts both jobs all the same.

## HOST-REAL once more (T090 step 1)

**It had to run:** `host/src/host_methods.h`, `plugin_session.h` and `plugin_ui_calls.h` were written at 10:17, after T040's
build (09:47) and its HOST-REAL (09:49). No other file under `host/`, `fixture-plugin/`, `src/host/`, `src/metadata/` or
`contracts/host-protocol/` is newer than that run.

At HEAD `d967cebd5` with the uncommitted edits of G1 to G9, with the commands of `records/snapshots.md` step 1 and output
under `F:/tmp/gate/p12-t090/`:

- The capped build of the four targets: exit 0. It compiled the host's and the host tests' sources again and nothing of the
  fixture. `check-build-warnings: OK (no warnings in F:/tmp/gate/p12-t090/build.log)`.
- The gate, with a new empty message directory: exit 0, 106 message logs, last line

```
GATE GREEN krate_demo_host_tests cases=101 assertions=12700 | krate_demo_fixture_tests cases=46 assertions=36210 wall=18.3s workers=7 logs=F:\tmp\gate\p12-t090\gate
```

- HOST-REAL, with `-t '^(?!.*spec B-13)'`: exit 0, exactly 1 skipped (`host-real.log`):

```
 Test Files  3 passed (3)
      Tests  19 passed | 1 skipped (20)
```

| Binary (below `build/krate-demo-probes/`) | SHA-256 |
|---|---|
| `bin/Release/krate_demo_host.exe` | `cc3f46364ec45c8031cb2eebd8b51b856e5ee632312f4aea977ff648ec725e44` |
| `bin/Release/krate_demo_host_tests.exe` | `550227bb06954dc34f43c19b80d16b5252bc395f9edcd50e7101b562733f0276` |
| `bin/Release/krate_demo_fixture_tests.exe` | `176d39ff99a7950e3b972681da866154fbc110d40597cc73de379897e0e5bc32`, as in T040 |
| `VST3/Release/KrateDemoFixture.vst3/Contents/x86_64-win/KrateDemoFixture.vst3` | `2184881a3e43405979d305b8a8afd1d886833c466019deb7e2dc109d949c62d4`, as in T040 |

These are the hashes of that build. The binaries the lanes used are in `records/lane-b12/result.json`.

**Once more at 12:30, by the main loop:** `presentation_bridge.cpp` was edited at 11:52 (a clang-tidy fix) and the
host built again at 11:53, so the two hashes above are of that build. The same HOST-REAL command with
`metadata-profundum.test.ts` added and `KRATE_DEMO_PROFUNDUM_VST3` set to the ON bundle of the probes tree: exit 0,
`Test Files  3 passed (3)`, `Tests  31 passed | 1 skipped (32)`.

## Cases outside the local gates

Plan §7.5. The compliance file copies this list and says who ran each case and where its record is.

| Case | Needs | Enabled by | Runs in |
|---|---|---|---|
| `KrateDemoHostWindow_PresentationEditorClosed`, `KrateDemoHostWindow_CloseDuringHighlight` | a real window | tag `[.][krate-demo-host-window]` (`presentation_window_test.cpp:218`, :259) | C12 |
| `KrateDemoHost_PresentationRealtimeBound` | a quiet machine | tag `[performance]` (`presentation_audio_test.cpp:385`) | B12 |
| `presentation-fixture.test.ts` | a real window | `KRATE_DEMO_PRESENTATION_EDITOR=1` with `KRATE_DEMO_HOST_EXE` and `KRATE_DEMO_FIXTURE_VST3` | C12 |
| `metadata-profundum.test.ts` | the Profundum bundle | `KRATE_DEMO_HOST_EXE`, `KRATE_DEMO_PROFUNDUM_VST3` | CI |
| `host-real.test.ts:552`, "FR-071 (spec B-13)" | a real window that takes the focus | `KRATE_DEMO_HOST_EXE`, `KRATE_DEMO_FIXTURE_VST3`; HOST-REAL leaves it out by name | C12, CI |

## Not needed, and why

From the spec (`spec.md:958-969`):

- A new build of the ON bundle of Profundum, its bundle check and pluginval **for this phase's own proof**: Phase 11's lane
  B11 passed them on this source (SC-029). B11 runs again only because W11 needs it for the current HEAD.
- A build of an OFF plugin bundle in `build/windows-x64-release`, which would install and need the user to unload the
  plugin: no product source changes. Phase 11's U11 builds the one that C12 uses.
- `node tools/gen-screenshots.js`: no editor changes.
- The CPU lane: no plugin's `process()` and no part of the host's audio loop changes; SC-006's one timing case runs in B12.
  If `node tools/affected-tests.js --timing --base <ref>` nevertheless names a case, the main loop runs it alone.
- An authoring trial with an LLM: Phase 16. Voice files: none are used.
