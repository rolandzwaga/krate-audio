# Krate Demo Phase 11: the lane register

- **Task:** T091 (`specs/krate-demo-phase11/tasks.md:917-938`). **Date:** 2026-12-25.
- Platform: Windows only (user ruling 2026-12-15). Nothing here runs on macOS, Linux or WSL.
- **Sources:** spec "Lanes that need the user or the main loop" (`spec.md:847-861`) and the SC rows (`spec.md:776-826`,
  cited per lane); plan §6 "Safety" (`plan.md:703`), §7.3 (`plan.md:843-852`), §8 "Build integration" (`plan.md:881`),
  §10 "Lanes" (`plan.md:989-1026`); tasks.md "Lanes" (`tasks.md:106-120`), corrections 1 and 5 (:124-136), T003, T044 to
  T047 (the scripts), T090 and T092. Form: `specs/krate-demo-phase10/evidence/lanes.md`.
- **Phase base:** `c91dfcbdb168404528c1b2347d46b0f87ce5cbe4` (`records/start.md:3`), read by `phaseBase()`
  (`lane-common.mjs:34-39`). At this file's writing HEAD is that same commit: the phase is not committed yet.
- **Order:** S11 (done, before the code), commit, O11, A11, B11, W11, U11, then CI. This is correction 5's order
  (`tasks.md:135-136`), not the shorter one of `spec.md:860`: O11 is the first time the OFF tree sees the change.

## Rules shared by the lanes

- **Who:** the main loop runs every lane except CI, one at a time, with nothing else running. No agent of the workflow
  runs one and none is in a gate. The user prepares the desktop for W11, unloads Profundum for U11 and opens the pull
  request for CI.
- **Exit codes, all six scripts:** 0 passed; 1 a check failed, and the last line (`lane-<id>: FAIL ...`) names which;
  2 usage or a failed precondition (`lane-<id>: refused: ...`), nothing launched and nothing written.
- **Exit 2 is not a red SC.** Put the precondition right and start the lane again.
- **Busy machine.** Every script refuses while CMake, MSBuild, `cl.exe`, clang-tidy, the spike, a `*_tests.exe` or
  `run-gate.js` runs (`busyMachine()`, `specs/krate-demo-phase3/evidence/lane-common.mjs:14`, :32).
- **Settings.** Whatever loads the plugin or opens its editor runs on a redirected profile with a seeded
  `update_state.json`; a changed seed fails the lane (`plan.md:996-999`).
- **Records.** `specs/krate-demo-phase11/evidence/records/lane-<id>/result.json` holds HEAD, the phase base, every step,
  `passed` and `lastLine`, with the logs beside it. A run that passes its preconditions replaces the whole folder.
- **HEAD.** Run O11 to U11 on one commit and commit their records afterwards. W11 accepts only a B11 record that names the
  current HEAD, so any commit between B11 and W11, a records-only one included, means B11 again.
- **Do not run `node tools/clean-test-output.js --apply` before U11 has passed.** It deletes everything under `F:/tmp`,
  which holds S11's base images, and `build/krate-demo-probes`.

## Lane S11: the base screenshots (done)

| Field | Value |
|---|---|
| SC | SC-027, base render (`spec.md:810-813`) |
| Who | Main loop |
| First | Before the first code change of the phase. The script refuses when `plugins/`, `dsp/`, `cmake/` or `CMakeLists.txt` differs from the phase base |
| Exact command | `node specs/krate-demo-phase11/evidence/lane-s11-base-shots.mjs` |
| What it does | Capped build of `profundum_tests` in `build/windows-x64-release` (OFF); then `tools/gen-screenshots.js profundum --no-build --out F:/tmp/krate-demo-phase11/base`; a SHA-256 per image. Builds no bundle and installs nothing |
| Record | `records/lane-s11/`: `result.json`, `build.log`. The images stay in `F:/tmp/krate-demo-phase11/base` for U11 |
| On a red | Not applicable: passed. **It cannot run again on the changed tree.** If a base image is lost or changed, U11 refuses: stop, and render the base again from a checkout of the phase base |
| Status | **Passed 2026-12-25** at the phase base: `lane-s11: PASS 19 images in F:/tmp/krate-demo-phase11/base, 1 equal to the committed image`. That 18 images differ from `plugins/profundum/images/` is reported, never a failure: U11 compares with this base, not with the committed images. All 19 files still had their recorded hashes when this file was written |

## Lane O11: the OFF tree and the fingerprints

| Field | Value |
|---|---|
| SC | SC-022, OFF half (`spec.md:793-796`); SC-023 (:797-799); SC-025, OFF build log (:805) |
| Who | Main loop, alone |
| First | The phase is committed: `plugins/`, `dsp/`, `cmake/`, `tests/`, `tools/` and `CMakeLists.txt` are clean. The closing gate has built the ON tree's `profundum_tests`; the script refuses when that file is older than a C++ file the phase changed. Then build it first: `"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target profundum_tests -- -m:2 /nr:false` |
| Exact command | `node specs/krate-demo-phase11/evidence/lane-o11-off-tree.mjs` |
| What it does | Removes Profundum's object folders in `build/windows-x64-release`, so that the log shows every warning; capped build of `profundum_tests` there, never the bundle, so nothing is installed; `tools/check-build-warnings.js` on the log; SC-022's filter through `run-gate.js --share 4 --base <phase base>`; `Profundum_BlockRate_ReferenceFingerprint` by name in the OFF and in the ON tree; `tools/compare-block-rate-fingerprints.js` on the two files |
| Pass | Exit 0, last line `lane-o11: PASS GATE GREEN ...`. The gate must have run `Profundum_PresetStatePaths`, `Profundum_ProcessAllocatesNothing` and `Profundum_CommittedPresetTreeMatches`, and the OFF tree's cache must say `KRATE_PRESENTATION_API:BOOL=OFF` |
| Record | `records/lane-o11/`: `result.json` and one log per step (`build`, `warnings`, `gate`, `fingerprint-off`, `fingerprint-on`, `compare`). Shard logs: `F:/tmp/gate/krate-demo-phase11-off` |
| On a red | A red case or a warning means that the published build changed: fix the code, never an existing assertion. A fingerprint difference means that the ON build sounds different: `process()` must not change, so find the cause; never widen a tolerance |
| Status | **Passed 2026-12-25** at `b7d49710e`: `lane-o11: PASS GATE GREEN profundum_tests cases=247 assertions=6641565 wall=369.5s workers=7 logs=F:\tmp\gate\krate-demo-phase11-off \| compare-block-rate-fingerprints: OK - 91 scenarios within the B2 tolerances`. Not repeated after the W11 fixes: the four files they change (`src/ui/presentation_{editor,menus}.cpp`, `tests/unit/presentation/presentation_{tabs,tooltip}_test.cpp`) lie wholly inside `#if KRATE_PRESENTATION_API`, so the OFF code is the same, and they draw only, so the ON sound is too |

## Lane A11: AddressSanitizer

| Field | Value |
|---|---|
| SC | SC-018 (`spec.md:776-777`) |
| Who | Main loop, alone (correction 1, `tasks.md:124`) |
| First | O11 passed. The phase is committed. **The script checks neither:** with changed tracked files it still runs and writes `trackedChanges: true`, and such a record does not count for HEAD |
| Exact command | `node specs/krate-demo-phase11/evidence/asan-lifecycle.mjs` |
| What it does | Configures `build-asan` with `ENABLE_ASAN` and `KRATE_PRESENTATION_API` ON and both install switches OFF; checks that Release has `/Zi` (PD10, `plan.md:1067`); capped build of `profundum_tests`; the filter `[presentation][lifecycle]` with the usual exclusions through `run-gate.js --share 4 --base <phase base>`; searches every shard log for `ERROR: AddressSanitizer` |
| Pass | Exit 0, last line `lane-a11: PASS <n> cases, 0 AddressSanitizer reports in <m> shard logs`. The gate ran as many cases as the executable lists for the filter, and the cases of SC-015, SC-016 and SC-017 are among them |
| Record | `records/lane-a11/`: `result.json`, `configure.log`, `build.log`, `gate.log`. Shard logs: `F:/tmp/gate/krate-demo-phase11-asan` |
| On a red | A report is a real memory error. `result.json` `reports` names the shard log and the line; read the stack there and fix the cause. Never exclude a case |
| Status | **Passed 2026-12-25** at `6a7d3ad0f`, after the W11 fixes: `lane-a11: PASS 3 cases, 0 AddressSanitizer reports in 3 shard logs`, `trackedChanges: false`. Two repeats before it passed too but did not count: the script deleted its committed record before it read the state of the tree, fixed in `6a7d3ad0f` (its own unit tests were not run, the test-scope hook refuses them for a file under `specs/`). First pass: at `b7d49710e` |

## Lane B11: the ON bundle

| Field | Value |
|---|---|
| SC | SC-026 (`spec.md:808-809`) |
| Who | Main loop. It builds the bundle target `Profundum`, which no agent builds |
| First | The phase is committed. Both install switches of `build/krate-demo-probes` are OFF and its `KRATE_PRESENTATION_API` is ON; the script checks this. The user has nothing to unload |
| Exact command | `node specs/krate-demo-phase11/evidence/lane-b11-build.mjs` |
| What it does | Lists the system folders; capped build of `Profundum`, `krate_demo_fixture_tests` and `krate_demo_host_spike` in the phase tree; `tools/check-build-warnings.js` on the log; `tools/check-presentation-absent.js` on the bundle, which must exit **1** (the positive control); the hidden case `KrateDemoFixture_ProfundumThroughBundle` by name; `tools/pluginval.exe --strictness-level 5` on the bundle by its path in the build tree; lists the system folders again, which must be identical |
| Pass | Exit 0, last line `lane-b11: PASS bundle check exit 1, KrateDemoFixture_ProfundumThroughBundle passed, pluginval exit 0, system folders identical` |
| Record | `records/lane-b11/`: `result.json` with path and SHA-256 of the three binaries that W11 checks, and the logs. The two `listing-*.json` hold real paths of this machine and stay local (`.gitignore:112`) |
| On a red | Pluginval's exit code is the verdict. Bundle check exit 0: the option did not reach the bundle; exit 2: the bundle is missing. System folders not identical: stop and tell the user which paths changed, before anything else runs |
| Status | **Passed 2026-12-26** at `aaf96dbc7`: `lane-b11: PASS bundle check exit 1, KrateDemoFixture_ProfundumThroughBundle passed, pluginval exit 0, system folders identical`; the Profundum bundle has the same SHA-256 as before. It ran again because Phase 13 changed `plugins/seraphis/`, after which lane B12 asks for a new B11 record. Before: **Passed 2026-12-25** (last run at `4c29cc47f`): `lane-b11: PASS bundle check exit 1, KrateDemoFixture_ProfundumThroughBundle passed, pluginval exit 0, system folders identical` |

## Lane W11: the ON bundle in a real window

| Field | Value |
|---|---|
| SC | SC-028 (`spec.md:814-823`) |
| Who | Main loop, on the user's desktop, unattended |
| First | B11 passed for the current HEAD and its binaries are unchanged on disk. The user: desktop unlocked, Windows notifications off, nobody at the mouse or keyboard until the lane ends. FFmpeg with `ddagrab` on `PATH`; this lane does not read `KRATE_DEMO_FFMPEG`. The script does not check the notification setting; it only refuses a locked desktop |
| Exact command | `node specs/krate-demo-phase11/evidence/lane-w11-window.mjs` |
| What it does | Starts the spike twice in window mode on the B11 bundle, with a profile seeded for zoom 100 and then 150; checks the window size first; then performs the 14 frames of SC-028 through the Presentation API, waits for each operation to complete and captures the client area only. Builds nothing, installs nothing, sends no input event |
| Then | The main loop opens all 28 PNGs and replaces every `yes / no` in `records/lane-w11/judgement.md` with its answer. A menu or tooltip frame is a yes only when it is drawn in the editor's own colours and font (FR-059) |
| Pass | Exit 0, last line `lane-w11: PASS 2 runs of 14 frames; now fill in .../judgement.md`, **and** 28 answers "yes". Exit 0 alone does not prove SC-028 |
| Record | `records/lane-w11/`: `result.json`, `zoom-100/` and `zoom-150/` with the PNGs and the spike's log, `judgement.md` |
| On a red | The last line names the zoom, the step and the reason. Judge the frames only after exit 0: a new run replaces the folder, `judgement.md` included. An answer "no" is a red like any other. A notification or another window over the editor spoils a frame: run again, no code change |
| Status | **Passed 2026-12-25** (run 2, at `4c29cc47f`): `lane-w11: PASS 2 runs of 14 frames`, 28 of 28 answers "yes". Run 1 (2026-12-25, at `b010e829d`): the script passed, the judgement did not. 1. After `select` the page and tab strips still marked MAIN and SECTIONS (`page-sections`, `page-modulation`, `page-settings` and the frames on those pages). 2. Controls behind an open menu showed through it (`menu-anchor-waveform`, `menu-character-type`). Both at both zooms, both in the ON-only code, both fixed test-first (FR-023, FR-059, SC-006, SC-041) |

## Lane U11: the published bundle is unchanged

| Field | Value |
|---|---|
| SC | SC-027 (`spec.md:810-813`) |
| Who | Main loop, after the user's step |
| First | **The user has unloaded Profundum from every host and has said so.** This build replaces `%LOCALAPPDATA%\Programs\Common\VST3\Profundum.vst3` (`cmake/KratePlugin.cmake:373-387`) and copies the factory presets to `%PROGRAMDATA%\Krate Audio\Profundum` (:420-428). Also: the phase is committed; S11's 19 base images are unchanged; FFmpeg answers, on `PATH` or in `KRATE_DEMO_FFMPEG` |
| Exact command | `node specs/krate-demo-phase11/evidence/lane-u11-off.mjs --plugin-unloaded` |
| The flag | `--plugin-unloaded` is the main loop's statement that the user has unloaded the plugin. Never pass it on an assumption; without it the script exits 2 |
| What it does | Capped builds of `Profundum` and `profundum_tests` in `build/windows-x64-release` (OFF) and of `profundum_tests` in `build/krate-demo-probes` (ON), with the warning check on both logs; `tools/check-presentation-absent.js` on the OFF bundle, which must exit **0**; pluginval at strictness 5 on the bundle in the build tree, not on the installed copy; the screenshots of both builds into `F:/tmp/krate-demo-phase11/off` and `on`; each compared with S11's base, pixel by pixel, tolerance 0. Nothing is written under `plugins/profundum/images/` |
| Pass | Exit 0, last line `lane-u11: PASS bundle check exit 0, pluginval exit 0, 19 images OFF and ON equal to the base` |
| Record | `records/lane-u11/`: `result.json` with a row per image, and the logs. The two renders are deleted on a pass and kept on a red |
| Afterwards | Tell the user that Profundum can be loaded again; the installed plugin is then the OFF build of HEAD, also after a red that came later than the build |
| On a red | A failed copy into the VST3 folder means that a host still holds the plugin: ask the user again. An image that differs: compare the kept render with the base. A difference in the OFF render means that the published look changed, which this phase forbids. Never render a new base to make it pass |
| Status | **Passed 2026-12-25** (run 2, at `0de1ce6fa`): `lane-u11: PASS bundle check exit 0, pluginval exit 0, 19 images OFF and ON equal to the base`. Run 1 failed at `4c29cc47f`. Builds, warnings, bundle check and pluginval passed. 18 of 19 images differ from the base (1 to 169 pixels each, at most 45 of 255 per channel), with the same counts OFF and ON. OFF and ON are equal in every pixel. 14 of the 19 are also equal to the images committed before this phase (`plugins/profundum/images/`), and the other 5 differ from them only at the version label. The code of the phase base, rendered again the same afternoon, equals HEAD in 19 of 19 images, so the base of 03:15 is off and the code is not (`records/u11-diagnosis.md`). User ruling 2026-12-25: that render replaces the base (SC-027), tolerance still 0 |

## Lane CI: Windows CI on the roadmap pull request

| Field | Value |
|---|---|
| SC | SC-029 (`spec.md:824-826`) |
| Who | **The user.** Nothing in this phase pushes or triggers a workflow |
| First | All other lanes passed. The user opens the one roadmap pull request into `main` |
| Exact command | none |
| What it does | Runs `demo-ci.yml` and `ci.yml`; the steps that count are under PENDING-CI |
| Exit codes | none: the result of the jobs |
| Record | The run URL below, and the job log lines in `specs/krate-demo-phase11/compliance.md` |
| On a red | Read the log of the new run and name the failing step and target; fix it in a new commit, then apply the stop rule below |
| Status | PENDING-CI |

## Order and stop rule

1. Order: O11, A11, B11, W11, U11, one at a time, then CI.
2. Exit 1, or a "no" in `judgement.md`, stops the row. The cause is fixed in a **new commit**; no bar, tolerance, filter or
   base image is changed to make a lane pass. A finding that only the user can decide goes to the user at once.
3. After the fix, only the lanes whose input changed run again, in the same order:

| Lane | Runs again when this changed since its record |
|---|---|
| O11, A11 | `plugins/`, `dsp/`, `cmake/`, `tests/`, `extern/` or `CMakeLists.txt`; or the lane's own script |
| B11 | the same paths, or `apps/krate-demo/`; and always when W11 has to run on a newer HEAD |
| W11 | B11's bundle or spike, `apps/krate-demo/probes/`, or the lane's own script |
| U11 | the paths of O11, or the lane's own script. Ask the user again to unload Profundum |

4. A record that stays valid names an older HEAD. The compliance row then cites that HEAD and the empty
   `git diff --name-only <record HEAD> HEAD -- <paths above>`.
5. A fix under `plugins/` also repeats the closing gate (NATIVE), which is the ON half of SC-022 and builds the ON binary
   that O11 needs.
6. Until its record exists, a compliance row stays **PENDING-LANE**: SC-018, SC-022 (OFF), SC-023, SC-025 (OFF log), SC-026,
   SC-027, SC-028. SC-029 stays **PENDING-CI** (`tasks.md`, "Notes for the comply step").

## PENDING-CI

Only the roadmap pull request proves these. Line numbers are those of the working tree at this file's writing, with T090's
change in `demo-ci.yml`.

| SC | Job | Step (file:line) | What proves it |
|---|---|---|---|
| SC-029 | `demo-ci.yml` `native-windows` (:212) | "Configure CMake (KRATE_PRESENTATION_API=ON)" (:267), "Build native targets" (:272) | Green; `Profundum` and `profundum_tests` are built ON, install switches OFF (:270, :276) |
| SC-029 | `demo-ci.yml` `native-windows` | "Compiler warning check" (:283) | Notice `no compiler warning in the native build log` |
| SC-029 | `demo-ci.yml` `native-windows` | "Presentation bundle check positive control" (:295) | Notice `the bundle check found the presentation interface in the fixture and in Profundum (exit 1 each, as expected)` |
| SC-029 | `demo-ci.yml` `native-windows` | "Run Profundum editor and presentation tests" (:332) | `GATE GREEN` with a case count, and the notice `the presentation, ui and lifecycle cases passed with the option ON and the settings seed is unchanged` |
| SC-029 | `ci.yml` `build-windows` (:480) | "Validate + resource-check built bundles" (:713), absence check (:758) | Green, with `check-presentation-absent: no presentation interface IID in <n> bundle(s)`, and `Profundum.vst3` among the bundles the same step names (`check-bundle.js`, :755: `OK   <name>: ...`). The absence check prints only the number, and only bundles of changed plugins are passed to it (:747-750), so a green step that does not name Profundum proves nothing |
| SC-022 (OFF suite, in addition to O11) | `ci.yml` `test-windows` (:1689) | "Run shard" (:1713), 8 shards | All shards green |

Run URL and job results: (filled in by the main loop once the user reports the run).

## Not needed by this phase

- An authoring trial and voice files: no demo file, format or narration changes.
- The CPU lane (`tools/run-cpu-tests.js`): `process()` does not change (`spec.md:860-861`).
- Pluginval in a gate: it runs in B11 and U11 only (`plan.md:1026`).
