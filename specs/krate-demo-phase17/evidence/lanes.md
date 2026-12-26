# Krate Demo Phase 17: the lane register

- **Task:** T143 (`specs/krate-demo-phase17/tasks.md:980`). **Date:** 2026-12-26.
- Platform: Windows only (user ruling 2026-12-15). Nothing here runs on macOS, Linux or WSL.
- **Sources:** spec "Lanes that need the user or the main loop" (`spec.md:798`), its two gate commands (:598-617) and the SC rows
  (cited per lane); plan §7.6 (`plan.md:974`), §10 (:1128) and §11; `tasks.md` corrections 6 and 7 (:128-130) and T143; the
  scripts in this folder and those of Phases 11 and 13. Form: `specs/krate-demo-phase16/evidence/lanes.md`.
- **Phase base:** `766d9eddb97e0118595ad98303daa044806a3430` (`records/start.md`), read by `phaseBase()` in `lane-common.mjs`.
- **Order:** code committed, O17, S17, A17, B17, W17, CI.
- **Open now:** CI only. The five other lanes passed at HEAD `92f9248fb`.

| Lane | SC | First | Command |
|---|---|---|---|
| O17 | 010, 024, 025, 028 | code committed; nothing else running | `node specs/krate-demo-phase17/evidence/off-tree.mjs` |
| S17 | 005, 006, 012 | O17 passed; nothing else running | four gate runs, then `vocabulary.mjs`; see its entry |
| A17 | 016 | code committed; nothing else running | `node specs/krate-demo-phase17/evidence/lane-a17-asan.mjs` |
| B17 | 029 | A17 passed for HEAD; nothing else running | `node specs/krate-demo-phase17/evidence/lane-b17-build.mjs` |
| W17 | 030, 033 | **the user** unlocks the desktop, turns notifications off and agrees to the session; B17 passed for HEAD; FFmpeg | nine steps; see its entry |
| CI | 031 | **the user** opens the one roadmap pull request | none |

## Rules shared by the lanes

- **Who:** the main loop runs every lane except CI, one at a time, with nothing else running. No agent of the workflow runs one and
  none is in a gate.
- **Every command starts in the repository root.** `<HEAD>` stands for the output of `git rev-parse --short HEAD`. A script reads no
  stdin and asks nothing.
- **Exit codes:** 0 passed; 1 a check failed, and the last line names which; 2 usage or a failed precondition
  (`lane-<id>: refused: ...`), nothing started. Two exceptions: Phase 13's window script exits 1 while its frames wait for an answer,
  and A17 exits 2 with a record when a switch of its tree is wrong after the configure or the build.
- **Exit 2 is not a red SC.** Put the precondition right and start the lane again.
- **Busy machine.** The scripts refuse while a build, clang-tidy, a test executable or `run-gate.js` runs (`busyMachine()`). The
  commands of S17 do not check this themselves.
- **Records** are in `specs/krate-demo-phase17/evidence/records/`; a table's `records/...` means that folder. A script lane writes
  `result.json` with HEAD, the phase base, `passed` and `lastLine`, and replaces its whole folder on each run that is not refused;
  W17 replaces its files one by one. The `listing-*.json` files hold real paths of this machine and stay local (`.gitignore:112`).
- **No commit from the start of O17 to the end of W17.** B17 accepts only an A17 record for HEAD, W17 only a B17 record for HEAD, so a
  commit of records alone would make A17 and B17 run again. The records are committed after W17.
- **Commit subject.** Every commit of this phase has the words `phase 17` in its subject, the commit of the records included (PD9).
- **Nothing here installs a plugin,** so the user need not unload one. B17 and W17 build product bundles in trees whose install
  switches are OFF. O17 builds test executables only; it leaves the install switches of the user's product tree as they are.
- **Do not run `node tools/clean-test-output.js`** between O17 and the end of W17: it empties `F:/tmp`, which holds the shard logs that
  S17 reads.

## Lane O17: the OFF tree, the ON tree and the fingerprints

| Field | Value |
|---|---|
| SC | SC-010, OFF half (`spec.md:676`); SC-024 (:755); SC-025 (:760); SC-028, warnings (:773) |
| Who | Main loop, alone (correction 6, `tasks.md:128`) |
| What the user does first | Nothing |
| First | The code is committed: `plugins/`, `dsp/`, `cmake/`, `extern/`, `tests/`, `apps/krate-demo/` and `CMakeLists.txt` are clean. The script checks the switches: `build/windows-x64-release` has `KRATE_PRESENTATION_API` OFF; `build/krate-demo-probes` has it ON and both install switches OFF |
| Exact command | `node specs/krate-demo-phase17/evidence/off-tree.mjs` |
| What it does | In the OFF tree, then in the ON tree: deletes the object folders of the changed targets, so that the log shows every warning; one capped build of `profundum_tests`, `seraphis_tests` and `shared_tests`, in the ON tree also `krate_demo_fixture_tests` and `krate_demo_host_tests`; `tools/check-build-warnings.js`; SC-024's gate through the profile; both `..._BlockRate_ReferenceFingerprint` cases by name. Then `tools/compare-block-rate-fingerprints.js` per plugin. It never configures a tree |
| Record | `records/lane-o17/`: `result.json` and one log per step. Shard logs: `F:/tmp/gate/krate-demo-phase17-off` and `F:/tmp/gate/krate-demo-phase17-on` |
| Pass | Exit 0, last line `lane-o17: PASS OFF GATE GREEN ... \| ON GATE GREEN ... \| profundum ... \| seraphis ...`. Both gates ran the four cases that SC-024 names, and both build logs name `controller.cpp` twice. For SC-010, `cases-off.tsv` and `cases-on.tsv` hold `Seraphis_Phase11_ViewSurface_IsExactlyThreePlusSubController`; the script does not check that name |
| On a red | An OFF case or warning means that the published build changed: fix the code, never an existing assertion. A fingerprint difference means that the ON build sounds different: find the cause, never widen a tolerance. A changed install switch: stop and tell the user |
| Status | passed 2026-12-26 |

SC-028's other half, clang-tidy, is not in this lane. It has run: `records/tidy.md`. A change of a C++ file after that needs a new run.

## Lane S17: the closing gates, their time and the vocabulary

| Field | Value |
|---|---|
| SC | SC-005 (`spec.md:651`), SC-006 (:658), SC-012 (:682) |
| Who | Main loop, alone (correction 7, `tasks.md:130`). The time is measured as at the base, which the main loop also did |
| What the user does first | Nothing |
| First | O17 passed for HEAD: its build made the executables of the ON tree that are run here. Nothing else runs, before or during the runs |
| Exact commands | steps 1 to 5 below, in this order. Each stands on one line, because `tools/hooks/guard-test-scope.js` judges line by line |
| Record | `records/suites/` and `records/vocabulary.json` |
| Pass | All four gates end with `GATE GREEN`. **Time:** the largest `wall_s` in `shard-times.tsv` of the better of runs 1 and 2 is not above **21.3 s**, the base's figure in `start.md`. **Cases:** the two time runs name every case of `cases-after.txt`, and rule 10 of `phase17-sources.test.mjs` finds no case of `cases-before.txt` lost without a line in `test-edits.md`. **Vocabulary:** exit 0, last line `VOCABULARY PASSED: ...` with 8 types and 10 actions for the fixture |
| Known before | The first form of the two conformance cases missed the limit (53.6 s and 45.5 s alone). After the remedy of the compliance round the slowest shard took 19.2 s: `records/conformance-time.md` |
| On a red | Over the time limit: first repeat the pair if something else was running. Otherwise SC-005's order of remedies: sweeps are merged first; if that is not enough, one registered case per group, and the lint then demands every group. **No element, action or zoom step is dropped.** A red case is a defect of the code or the probe. A red vocabulary: the printed lines name what is missing; no record is written |
| Status | passed 2026-12-26; the time runs were repeated once, see `records/suites/repeat.md` |

1. `mkdir -p specs/krate-demo-phase17/evidence/records/suites`
2. The time, twice, with `<n>` = 1 and then 2 (plan 7.6, `<ref>` = the phase base):

```bash
node specs/krate-demo-phase17/evidence/test-profile.mjs node tools/run-gate.js --bin build/krate-demo-probes/bin/Release --scope all --share 4 --out F:/tmp/krate-demo-phase17/gate-<HEAD>-<n> --case-times F:/tmp/krate-demo-phase17/cases-<HEAD>-<n>.tsv --filter '[presentation]~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' profundum_tests seraphis_tests shared_tests > specs/krate-demo-phase17/evidence/records/suites/time-<n>.txt # gate-all-ok: SC-005, the same run at the base and at the close # change-base: 766d9eddb97e0118595ad98303daa044806a3430
```

3. The closing gate of the plugins and the helper (`spec.md:602`):

```bash
node specs/krate-demo-phase17/evidence/test-profile.mjs node tools/run-gate.js --bin build/krate-demo-probes/bin/Release --base 766d9eddb97e0118595ad98303daa044806a3430 --share 4 --out F:/tmp/krate-demo-phase17/close-<HEAD>-plugins --filter '[presentation]~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' profundum_tests seraphis_tests shared_tests > specs/krate-demo-phase17/evidence/records/suites/gate-plugins.txt
```

4. The closing gate of the fixture (`spec.md:611`):

```bash
node specs/krate-demo-phase17/evidence/test-profile.mjs node tools/run-gate.js --bin build/krate-demo-probes/bin/Release --base 766d9eddb97e0118595ad98303daa044806a3430 --share 4 --out F:/tmp/krate-demo-phase17/close-<HEAD>-fixture --filter '[krate-demo][fixture]~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' krate_demo_fixture_tests > specs/krate-demo-phase17/evidence/records/suites/gate-fixture.txt
```

5. The vocabulary, while the shard logs of steps 3 and 4 still exist:

```bash
node specs/krate-demo-phase17/evidence/vocabulary.mjs specs/krate-demo-phase17/evidence/records/suites/gate-plugins.txt specs/krate-demo-phase17/evidence/records/suites/gate-fixture.txt
```

Then copy into `records/suites/`: `shard-times.tsv` of each of the four `--out` folders as `shard-times-1.tsv`, `shard-times-2.tsv`,
`shard-times-plugins.tsv` and `shard-times-fixture.tsv`, and the two files of `--case-times` as `case-times-1.tsv` and
`case-times-2.tsv`. The seconds of `Profundum_PresentationConformance` and `Seraphis_PresentationConformance` in the better run go into
`compliance.md` (SC-005).

**The `--out` folders of steps 3 and 4 must be new.** The vocabulary reads every log in them, and a log of an earlier run gives a line
twice, which is a red. For a repeat at the same HEAD, delete the folder first, by its full name.

## Lane A17: AddressSanitizer

| Field | Value |
|---|---|
| SC | SC-016 (`spec.md:703`) |
| Who | Main loop, alone |
| What the user does first | Nothing |
| First | The code is committed and nothing else runs; the script refuses otherwise |
| Exact command | `node specs/krate-demo-phase17/evidence/lane-a17-asan.mjs` |
| What it does | Configures `build-asan` with `ENABLE_ASAN` and `KRATE_PRESENTATION_API` ON and both install switches OFF, and reads them back; checks that Release has `/Zi`; one capped Release build of `profundum_tests`, `seraphis_tests` and `krate_demo_fixture_tests`; the `[presentation][lifecycle]` and conformance cases of both plugins and the `[krate-demo][lifecycle]` and conformance cases of the fixture, through the profile and `run-gate.js`; searches every shard log for `ERROR: AddressSanitizer` |
| Record | `records/lane-a17/`: `result.json`, `configure.log`, `build.log`, `gate.log`. Shard logs: `F:/tmp/krate-demo-phase17/lane-a17-shards` |
| Pass | Exit 0, last line `lane-a17: PASS <n> cases, 0 reports`. The gate ran as many cases as the executables list, with every case of `REQUIRED_CASES` in the script among them |
| On a red | A report is a real memory error: `reports` in `result.json` names the shard log and the line. Fix the cause; never exclude a case. A required case that is not selected was renamed or lost its tag |
| Status | passed 2026-12-26 |

## Lane B17: the bundles, ON and OFF

| Field | Value |
|---|---|
| SC | SC-029 (`spec.md:777`) |
| Who | Main loop, alone. It builds the bundle targets `Profundum` and `Seraphis`, which no agent builds |
| What the user does first | Nothing. **It builds product bundles and installs nothing:** the install switches of both trees are OFF, so no plugin need be unloaded |
| First | The code is committed; A17 passed for HEAD; `build/krate-demo-probes` has the option ON and both install switches OFF; `F:/tmp/krate-demo-phase17/off-bundles` does not exist. The script checks all of it |
| Exact command | `node specs/krate-demo-phase17/evidence/lane-b17-build.mjs` |
| What it does | Lists the system VST3 folders and `ProgramData\Krate Audio`; configures the OFF tree `F:/tmp/krate-demo-phase17/off-bundles` without a download; one capped build per tree: `Profundum`, `Seraphis`, `krate_demo_host` and `KrateDemoFixture` ON, `Profundum` and `Seraphis` OFF; the warning check on both logs; `tools/check-presentation-absent.js` on the four bundles; pluginval at strictness 5 on the two ON bundles by path, with a redirected profile; reads the switches again; deletes the OFF tree; lists the system folders again |
| Record | `records/lane-b17/`: `result.json` with the SHA-256 of the binaries, which W17 checks, and the logs |
| Pass | Exit 0, last line `lane-b17: PASS bundle check exit 1 on 2 ON and exit 0 on 2 OFF bundles, pluginval exit 0 on 2 ON bundles, 0 warnings, system folders identical, install switches OFF` |
| On a red | A hit in an OFF bundle: presentation code reached the published build. No hit in an ON bundle: the option did not reach it, so the check proves nothing. Pluginval's exit code is its verdict. System folders not identical: stop and tell the user which paths changed, before anything else runs. `off-bundles already exists`: an interrupted run left it; delete that one folder by its full name |
| Status | passed 2026-12-26 |

## Lane W17: the real windows

| Field | Value |
|---|---|
| SC | SC-030 (`spec.md:782`) and the window half of SC-033 (:708) |
| Who | Main loop, on the user's desktop, unattended |
| What the user does first | **Agrees to the session, unlocks the desktop, turns Windows notifications off, and leaves mouse and keyboard alone from step 2 to the end of step 6.** The scripts do not see whether notifications are on |
| First | B17 passed for HEAD and its host and fixture are unchanged on disk. The four record folders `lane-b11`, `lane-w11` (Phase 11), `lane-b13` and `lane-w13` (Phase 13) are committed and unchanged. FFmpeg with `ddagrab` on `PATH`. `npm ci` done in `apps/krate-demo` |
| Exact commands | the nine steps below, in this order |
| What it does | The fixture's window case on B17's binaries; then the window lanes of Phases 11 and 13 with their own scripts, unchanged: 2 runs of 14 frames for Profundum and 2 sessions of 19 frames for Seraphis, at zoom 100 and 150 %. Their two build scripts build in `build/krate-demo-probes` only and install nothing. No script sends an input event |
| Record | `records/lane-w17/`: `fixture-window.log`, `fixture-window.json`, `result.json` and the copies `lane-b11/`, `lane-w11/`, `lane-b13/`, `lane-w13/`, without the listings |
| Pass | Step 9 exits 0 with the last line `lane-w17: PASS 28 of 28 and 38 of 38 frames judged yes, records of Phases 11 and 13 unchanged` |
| On a red | See "After a failure" below |
| Status | passed 2026-12-27; steps 1 to 6 took 8 minutes on the desktop |

| Step | Command | It ends with |
|---|---|---|
| 1 | `node specs/krate-demo-phase17/evidence/lane-w17.mjs --check` | exit 0. Exit 2: nothing may start; commit or restore what it names |
| 2 | `node specs/krate-demo-phase17/evidence/lane-w17.mjs --fixture` | exit 0, `lane-w17: the fixture's window case: PASS exit 0` |
| 3 | `node specs/krate-demo-phase11/evidence/lane-b11-build.mjs` | exit 0, `lane-b11: PASS ...` |
| 4 | `node specs/krate-demo-phase11/evidence/lane-w11-window.mjs` | exit 0, `lane-w11: PASS 2 runs of 14 frames; now fill in ...` |
| 5 | `node specs/krate-demo-phase13/evidence/lane-b13-build.mjs` | exit 0, `lane-b13: PASS ...` |
| 6 | `node specs/krate-demo-phase13/evidence/lane-w13-window.mjs` | **exit 1**, `lane-w13: frames taken; answer every line of ...`. That is right here; a last line with `FAIL` is not |
| 7 | none: the main loop opens **all 66 PNG files** and answers both `judgement.md` files | 28 and 38 lines with `yes` in place of `yes / no`, or `no` where the frame does not show what its line says |
| 8 | `node specs/krate-demo-phase13/evidence/lane-w13-window.mjs --judge` | exit 0, `lane-w13: PASS 2 sessions of 19 frames, every answer is yes` |
| 9 | `node specs/krate-demo-phase17/evidence/lane-w17.mjs --judge` | the line under "Pass" |

- The two files of step 7 are `specs/krate-demo-phase11/evidence/records/lane-w11/judgement.md` and
  `specs/krate-demo-phase13/evidence/records/lane-w13/judgement.md`. The answer cell holds only `yes` or `no`; a remark goes into the last
  column. No frame is sampled, compared by a script instead, or answered unseen.
- **No commit is made between step 1 and step 9.** All records of the session name HEAD, and the scripts refuse another one.
- Steps 3 to 6 overwrite the committed records of two closed phases. Step 9 copies the new ones to `records/lane-w17/`, compares each
  copy with its original, and then restores the four folders from git, also when a frame was judged "no".

**After a failure or an abort in steps 3 to 8:** save what is wanted from the four folders, then run
`node specs/krate-demo-phase17/evidence/lane-w17.mjs --restore`. It brings the four folders back from git and deletes the new files in
them. Then the cause:
- Another window or a notification in a frame: no code change. Start again with step 1. Step 2 need not run again while
  `fixture-window.json` is green for the same HEAD.
- A frame that is wrong, or a failed operation: a defect. Fix it, commit, and follow "Order and restarts".
- When step 9 failed, read its last line. If it says that the four folders were not restored, the only new records are still in them: save
  them, then `--restore`. Otherwise they are restored already, and the frames are in `records/lane-w17/`.

## Lane CI: Windows CI on the roadmap pull request

| Field | Value |
|---|---|
| SC | SC-031 (`spec.md:788`) |
| Who | **The user.** Nothing in this phase pushes or triggers a workflow |
| What the user does first | Opens the roadmap's one pull request into `main` |
| Exact command | none: the pull request triggers `.github/workflows/demo-ci.yml` and `.github/workflows/ci.yml` |
| What it runs | The steps that count are under "PENDING-CI" below |
| Record | The job's log lines, quoted in `specs/krate-demo-phase17/compliance.md`; the run URL and result in the table below |
| Pass | Every row of the table below holds |
| On a red | Read the log of the new run and name the failing step and target. Fix it in a new commit, then follow "Order and restarts". No test is skipped |
| Status | PENDING-CI |

## Order and restarts

1. Code committed, O17, S17, A17, B17, W17, then the commit of the records, then CI whenever the user opens the pull request.
2. **A change of code after a lane makes that lane and the later ones run again.** Code is everything under `plugins/`, `dsp/`, `cmake/`,
   `extern/`, `tests/`, `apps/krate-demo/` and `CMakeLists.txt`. The change is committed first, with `phase 17` in the subject. Before W17
   runs again, the user is asked again.
3. A red stops the lanes after it. No bar, tolerance, filter or workload is changed to make a lane pass. A finding that only the user can
   decide goes to the user at once.
4. A change of a lane script makes that lane run again. If it needs a commit, HEAD moves, so A17 and B17 run again before W17.
5. Until its lane has passed, a compliance row stays **pending-lane**: SC-005 (time), SC-010 (OFF half), SC-012, SC-016, SC-024, SC-025,
   SC-028 (warnings), SC-029, SC-030 and SC-033 (window half). SC-031 stays **pending-ci**.

**B16 again before A16** (`specs/krate-demo-phase16/evidence/lanes.md`, lane B16, "Valid until"):

| Demanded when | Now |
|---|---|
| `records/start.md` records that the user asked for an early start, with Phase 16's A16 still open (SC-037, `spec.md:728`) | Not demanded. `start.md` says "No early start": V16, A16 and U16 had passed before the first code change |

This phase changes files under `plugins/` and `apps/krate-demo/host/`, so B16's record is no longer valid for a new run. If A16 is ever
repeated, B16 runs first. The passed A16 stays valid for the build it names.

## PENDING-CI

Only the roadmap pull request proves these. Line numbers are those of the working tree at this file's writing. The main loop fills in the
last column once the user reports the run.

| SC | Workflow and job | Step (file:line) | What proves it | Result |
|---|---|---|---|---|
| SC-031, helper built | `demo-ci.yml` `native-windows` (:212) | "Build native targets" (:272) | Green, with `krate_presentation_helper` in the target list (:276) and the notice `demo host, fixture, presentation library, Profundum, Seraphis and their tests built` | pending |
| SC-031, warnings | `demo-ci.yml` `native-windows` | "Compiler warning check" (:283) | Notice `no compiler warning in the native build log` | pending |
| SC-031, positive control | `demo-ci.yml` `native-windows` | "Presentation bundle check positive control" (:295) | Notice `the bundle check found the presentation interface in the fixture, in Profundum and in Seraphis (exit 1 each, as expected)` | pending |
| SC-031, conformance of the fixture | `demo-ci.yml` `native-windows` | "Run native tests" (:316) | Notice `demo host, fixture and shared test suites passed`, and in the step's log the line `PRESENTATION-CONFORMANCE {"plugin":"fixture",...,"findings":0}` | pending |
| SC-031, conformance of Profundum | `demo-ci.yml` `native-windows` | "Run Profundum editor and presentation tests" (:332) | `GATE GREEN` with a case count, and the step's notice. `Profundum_PresentationConformance` carries `[presentation]`, so the filter holds it | pending |
| SC-031, conformance of Seraphis | `demo-ci.yml` `native-windows` | "Run Seraphis editor and presentation tests" (:349) | `GATE GREEN` with a case count, and the step's notice. `Seraphis_PresentationConformance` carries `[presentation]`, so the filter holds it | pending |
| SC-031, no presentation code in the published bundles | `ci.yml` `build-windows` (:490) | "Validate + resource-check built bundles" (:723), absence check (:768) | `check-presentation-absent: no presentation interface IID in <n> bundle(s)`, with `Profundum.vst3` and `Seraphis.vst3` among the bundles that `check-bundle.js` names in the same step. Only bundles built in that run are checked | pending |
| SC-031, the new lint step | `ci.yml` `generated-artifacts` (:174) | "Plugin presentation lint (conformance probe present)" (:265) | Green: the self-test, then `lint-plugin-presentation: OK (9 plugins, 7 listed)` | pending |
| ORCH again | `demo-ci.yml` `orchestrator-windows` (:49) | every step, among them "vitest" (:89), "presentation wire tests" (:123) and "plugin-names check" (:199) | The job is green, with the notices `vitest run passed (<n> tests, none skipped)` and `no plugin name in a general orchestrator file` | pending |

- The two plugin steps print only their case counts: `run-gate.js` keeps the probe's printed line in shard logs that the job does not
  upload. The lint step proves that both cases are registered.
- Known risk: `native-windows` may run over its 60 minutes (plan R11). Splitting the job is a task of its own.

Run URL: (filled in by the main loop once the user reports the run).

## Not needed by this phase

| Not run | Reason |
|---|---|
| pluginval and `node tools/gen-screenshots.js` on the published build | SC-026 shows that its compiled text did not change, so neither can see this phase. B17 runs pluginval on the two ON bundles |
| The CPU lane (`tools/run-cpu-tests.js`) | `process()` does not change, and the lock-free proof is FR-034 |
| An authoring trial and voice files | No format, catalog or video changes |
